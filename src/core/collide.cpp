#include "collide.h"

namespace n {

// ---- time of intersection --------------------------------------------------

static double ToiPointVsPoint(const Vec2& p, const Vec2& v, const Vec2& target) {
    double dx = p.x - target.x, dy = p.y - target.y;
    double a = v.x * v.x + v.y * v.y;
    double b = 2 * (dx * v.x + dy * v.y);
    double c = dx * dx + dy * dy;
    if (c <= 0) return -1;
    if (std::fabs(a) < 0.0001) return 2;
    if (b >= 0) return 2;
    double disc = b * b - 4 * a * c;
    if (disc < 0) return 2;
    double q = -0.5 * (b - std::sqrt(disc));
    return Min(q / a, c / q);
}

static double ToiPointVsLine(const Vec2& p, const Vec2& v, const Vec2& a, const Vec2& b) {
    double dx = b.x - a.x, dy = b.y - a.y;
    double len = std::sqrt(dx * dx + dy * dy);
    dx /= len;
    dy /= len;
    double nx = -dy, ny = dx;
    double rx = p.x - a.x, ry = p.y - a.y;
    double dist = nx * rx + ny * ry;
    double speed = nx * v.x + ny * v.y;
    double along = dx * rx + dy * ry;
    double gap = std::fabs(dist);
    if (gap < 0) return (along < 0 || along > len) ? 2 : -1;
    if (dist * speed >= 0) return 2;
    double t = gap / std::fabs(speed);
    double at = along + t * (dx * v.x + dy * v.y);
    if (at < 0 || at > len) return 2;
    return t;
}

static double ToiPointVsArc(const Vec2& p, const Vec2& v, const Vec2& c, const Vec2& p0, const Vec2& p1) {
    double ax = p0.x - c.x, ay = p0.y - c.y;
    double r = std::sqrt(ax * ax + ay * ay);
    double dx = p.x - c.x, dy = p.y - c.y;
    double qa = v.x * v.x + v.y * v.y;
    double qb = 2 * (dx * v.x + dy * v.y);
    double qc = dx * dx + dy * dy - r * r;
    if (std::fabs(qa) < 0.0001) return 2;
    double disc = qb * qb - 4 * qa * qc;
    if (disc < 0) return 2;
    double q = -0.5 * (qb - std::sqrt(disc));
    double t0 = q / qa, t1 = qc / q;
    double bx = p1.x - c.x, by = p1.y - c.y;
    double cx = p1.x - p0.x, cy = p1.y - p0.y;
    double s0 = cx * -ay + cy * ax;
    double s1 = cx * -by + cy * bx;
    if (t0 < 0) t0 = 2;
    if (t1 < 0) t1 = 2;
    for (double* t : {&t0, &t1}) {
        if (*t <= 1) {
            double hx = p.x + *t * v.x - c.x;
            double hy = p.y + *t * v.y - c.y;
            double h0 = hx * -ay + hy * ax;
            double h1 = hx * -by + hy * bx;
            if (h0 * s0 <= 0 || h1 * s1 >= 0) *t = 2;
        }
    }
    return Min(t0, t1);
}

// ---- Segment ---------------------------------------------------------------

Segment Segment::Line(double x0, double y0, double x1, double y1, bool doubleSided) {
    Segment s;
    s.kind = doubleSided ? LinearDoubleSided : Linear;
    s.p0 = {x0, y0};
    s.p1 = {x1, y1};
    return s;
}

Segment Segment::Arc(double cx, double cy, double x0, double y0, double x1, double y1) {
    Segment s;
    s.kind = Circular;
    s.p0 = {x0, y0};
    s.p1 = {x1, y1};
    s.centre = {cx, cy};
    return s;
}

bool Segment::ClosestPointBackfacing(const Vec2& p, Vec2& out) const {
    if (kind != Circular) {
        double dx = p1.x - p0.x, dy = p1.y - p0.y;
        double ex = p.x - p0.x, ey = p.y - p0.y;
        double dot = dx * ex + dy * ey;
        double len2 = dx * dx + dy * dy;
        if (dot <= 0) out = p0;
        else if (dot >= len2) out = p1;
        else {
            double t = dot / len2;
            out.x = p0.x + t * dx;
            out.y = p0.y + t * dy;
        }
        if (kind == LinearDoubleSided) return false;
        return ex * -dy + ey * dx < 0;
    }
    double ax = p0.x - centre.x, ay = p0.y - centre.y;
    double bx = p1.x - centre.x, by = p1.y - centre.y;
    double qx = p.x - centre.x, qy = p.y - centre.y;
    double qa = qx * -ay + qy * ax;
    double qb = qx * -by + qy * bx;
    double cx = p1.x - p0.x, cy = p1.y - p0.y;
    double ca = cx * -ay + cy * ax;
    double cb = cx * -by + cy * bx;
    bool outsideA = qa * ca <= 0;
    bool outsideB = qb * cb >= 0;
    int corner = -1;
    if (outsideA) {
        corner = (outsideB && !(qx * cx + qy * cy <= 0)) ? 1 : 0;
    } else if (outsideB) {
        corner = 1;
    }
    if (corner == 0) out = p0;
    else if (corner == 1) out = p1;
    else {
        double r = std::sqrt(ax * ax + ay * ay);
        double d = std::sqrt(qx * qx + qy * qy);
        qx /= d;
        qy /= d;
        qx *= r;
        qy *= r;
        out.x = centre.x + qx;
        out.y = centre.y + qy;
    }
    double ox = out.x - p.x, oy = out.y - p.y;
    if (corner < 0) return ox * -cy + oy * cx > 0;
    double tx = ax, ty = ay;
    if (corner == 1) {
        tx = bx;
        ty = by;
    }
    if (tx * -cy + ty * cx < 0) {
        tx *= -1;
        ty *= -1;
    }
    return ox * tx + oy * ty > 0;
}

void Segment::ClosestPoint(const Vec2& p, Vec2& out) const {
    ClosestPointBackfacing(p, out);
}

double Segment::IntersectRay(const Vec2& pos, const Vec2& vel, Vec2& hit, Vec2& normal) const {
    double t0 = ToiPointVsPoint(pos, vel, p0);
    double t1 = ToiPointVsPoint(pos, vel, p1);
    double t2;
    if (kind == Circular) {
        Vec2 cp;
        ClosestPoint(pos, cp);
        double dx = pos.x - cp.x, dy = pos.y - cp.y;
        t2 = std::sqrt(dx * dx + dy * dy) <= 0 ? -1 : ToiPointVsArc(pos, vel, centre, p0, p1);
    } else {
        t2 = ToiPointVsLine(pos, vel, p0, p1);
    }
    double t = Min(Min(t0, t1), t2);
    if (t <= 1 && t >= 0) {
        hit.x = pos.x + t * vel.x;
        hit.y = pos.y + t * vel.y;
        double nx, ny;
        if (kind == Circular) {
            nx = hit.x - centre.x;
            ny = hit.y - centre.y;
        } else {
            nx = -(p1.y - p0.y);
            ny = p1.x - p0.x;
        }
        double len = std::sqrt(nx * nx + ny * ny);
        nx /= len;
        ny /= len;
        if (nx * vel.x + ny * vel.y > 0) {
            nx *= -1;
            ny *= -1;
        }
        normal.x = nx;
        normal.y = ny;
    }
    return t;
}

// ---- SegmentGrid -----------------------------------------------------------

void SegmentGrid::Clear() {
    for (auto& c : mCells) c.clear();
}

void SegmentGrid::Add(int x, int y, const Segment& s) { mCells[At(x, y)].push_back({s, -1}); }

void SegmentGrid::DoorAdd(int cell, const Segment& s, int id) { mCells[cell].push_back({s, id}); }

void SegmentGrid::DoorRemove(int cell, int id) {
    auto& c = mCells[cell];
    for (size_t i = 0; i < c.size(); i++)
        if (c[i].door == id) {
            c.erase(c.begin() + i);
            return;
        }
}

double SegmentGrid::IntersectCell(int cx, int cy, const Vec2& p, const Vec2& v, Vec2& hit, Vec2& n) const {
    double best = 2;
    Vec2 h, m;
    for (const Entry& e : mCells[At(cx, cy)]) {
        double t = e.seg.IntersectRay(p, v, h, m);
        if (t == -1) return -1;
        if (t < best) {
            best = t;
            hit = h;
            n = m;
        }
    }
    return best;
}

double SegmentGrid::Raycast(double x, double y, double dx, double dy, Vec2& hit, Vec2& normal) const {
    int cx = FloorInt(x / kCell), cy = FloorInt(y / kCell);
    int sx = 0, sy = 0;
    double tx = 999999, ty = 999999, stepX = 0, stepY = 0;
    if (dx < 0) {
        sx = -1;
        tx = (cx * kCell - x) / dx;
        stepX = kCell / -dx;
    } else if (dx > 0) {
        sx = 1;
        tx = ((cx + 1) * kCell - x) / dx;
        stepX = kCell / dx;
    }
    if (dy < 0) {
        sy = -1;
        ty = (cy * kCell - y) / dy;
        stepY = kCell / -dy;
    } else if (dy > 0) {
        sy = 1;
        ty = ((cy + 1) * kCell - y) / dy;
        stepY = kCell / dy;
    }
    if (sx == 0 && sy == 0) return -1;
    const double kReach = 2000;
    Vec2 p{x, y}, v{kReach * dx, kReach * dy};
    for (;;) {
        double t = IntersectCell(cx, cy, p, v, hit, normal);
        if (t == -1) return -1;
        if (t != 2) return t * kReach;
        if (tx < ty) {
            tx += stepX;
            cx += sx;
            if (cx < 0 || cx >= kCols) return -1;
        } else {
            ty += stepY;
            cy += sy;
            if (cy < 0 || cy >= kRows) return -1;
        }
    }
}

bool SegmentGrid::CanSee(const Vec2& from, const Vec2& target, double targetRadius) const {
    double dx = target.x - from.x, dy = target.y - from.y;
    double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < targetRadius) return true;
    dx /= dist;
    dy /= dist;
    dist -= targetRadius;
    Vec2 hit, normal;
    return dist < Raycast(from.x, from.y, dx, dy, hit, normal);
}

int SegmentGrid::ClosestPoint(const Vec2& p, double radius, Vec2& out) const {
    int side = 0;
    double best = 99999999;
    ForRegion(p.x - radius, p.y - radius, p.x + radius, p.y + radius, [&](const Segment& s) {
        Vec2 cp;
        bool back = s.ClosestPointBackfacing(p, cp);
        double dx = cp.x - p.x, dy = cp.y - p.y;
        double d2 = dx * dx + dy * dy;
        if (!back) d2 -= 0.1;       // prefer front faces when it's nearly a tie
        if (d2 < best) {
            out = cp;
            best = d2;
            side = back ? -1 : 1;
        }
        return true;
    });
    return side;
}

// ---- EdgeGrid --------------------------------------------------------------

void EdgeGrid::Clear() {
    for (int i = 0; i < kCells; i++) mTileX[i] = mTileY[i] = mDoorX[i] = mDoorY[i] = 0;
}

void EdgeGrid::DoorChange(int cell, bool horizontal, int delta) {
    uint8_t& v = horizontal ? mDoorX[cell] : mDoorY[cell];
    if (delta > 0) v++;
    else if (v > 0) v--;
}

bool EdgeGrid::IsEmpty(int x, int y, int dx, int dy) const {
    int i = Offset(x, y, dx, dy);
    return dy == 0 ? mTileX[i] == EDGE_EMPTY && mDoorX[i] == 0
                   : mTileY[i] == EDGE_EMPTY && mDoorY[i] == 0;
}

bool EdgeGrid::IsSolidIgnoringDoors(int x, int y, int dx, int dy) const {
    int i = Offset(x, y, dx, dy);
    return (dy == 0 ? mTileX[i] : mTileY[i]) == EDGE_SOLID;
}

bool EdgeGrid::IsEmptyColumn(int x, int y0, int y1, int dir) const {
    for (int y = y0; y <= y1; y++)
        if (!IsEmpty(x, y, dir, 0)) return false;
    return true;
}

bool EdgeGrid::IsEmptyRow(int y, int x0, int x1, int dir) const {
    for (int x = x0; x <= x1; x++)
        if (!IsEmpty(x, y, 0, dir)) return false;
    return true;
}

bool EdgeGrid::ScanHorizontal(int y0, int y1, int from, int to) const {
    return from == to || ScanHorizontalDir(y0, y1, from, to, to > from ? 1 : -1);
}

bool EdgeGrid::ScanHorizontalDir(int y0, int y1, int from, int to, int dir) const {
    for (int x = from; x != to;) {
        if (!IsEmptyColumn(x, y0, y1, dir)) return false;
        x += dir;
        if (x > 100 || x < -100) return false;
    }
    return true;
}

bool EdgeGrid::ScanVerticalDir(int x0, int x1, int from, int to, int dir) const {
    for (int y = from; y != to;) {
        if (!IsEmptyRow(y, x0, x1, dir)) return false;
        y += dir;
        if (y > 100 || y < -100) return false;
    }
    return true;
}

int EdgeGrid::SweepHorizontal(int y0, int y1, int from, int dir) const {
    int x = from;
    while (IsEmptyColumn(x, y0, y1, dir)) {
        x += dir;
        if (x > 100 || x < -100) return from;
    }
    return x;
}

int EdgeGrid::SweepVertical(int x0, int x1, int from, int dir) const {
    int y = from;
    while (IsEmptyRow(y, x0, x1, dir)) {
        y += dir;
        if (y > 100 || y < -100) return from;
    }
    return y;
}

// ---- shape tests -----------------------------------------------------------

double PenetrationSquareVsPoint(const Vec2& square, double half, const Vec2& p, Vec2& normal) {
    double dx = p.x - square.x, dy = p.y - square.y;
    double py = half - std::fabs(dy);
    if (0 < py) {
        double px = half - std::fabs(dx);
        if (0 < px) {
            if (py <= px) {
                normal.x = 0;
                normal.y = dy <= 0 ? -1 : 1;
                return py;
            }
            normal.y = 0;
            normal.x = dx <= 0 ? -1 : 1;
            return px;
        }
    }
    return 0;
}

bool OverlapCircleVsSegment(const Vec2& c, double r, const Vec2& a, const Vec2& b, double len) {
    double ex = c.x - a.x, ey = c.y - a.y;
    double dx = (b.x - a.x) / len, dy = (b.y - a.y) / len;
    double t = ex * dx + ey * dy;
    Vec2 cp;
    if (t <= 0) cp = a;
    else if (t >= len) cp = b;
    else {
        cp.x = a.x + t * dx;
        cp.y = a.y + t * dy;
    }
    double ox = c.x - cp.x, oy = c.y - cp.y;
    return ox * ox + oy * oy < r * r;
}

bool OverlapCircles(const Vec2& a, double ra, const Vec2& b, double rb) {
    double dx = b.x - a.x, dy = b.y - a.y;
    double r = ra + rb;
    return dx * dx + dy * dy < r * r;
}

}  // namespace n
