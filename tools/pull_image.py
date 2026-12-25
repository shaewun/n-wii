import sys,json,urllib.request as u,subprocess,os
repo,tag,out=sys.argv[1:4]
t=json.load(u.urlopen(f"https://auth.docker.io/token?service=registry.docker.io&scope=repository:{repo}:pull"))["token"]
def get(p,acc="*/*"):
    return subprocess.check_output(["curl","-sfL","-H","Authorization: Bearer "+t,"-H","Accept: "+acc,f"https://registry-1.docker.io/v2/{repo}/{p}"])
A="application/vnd.oci.image.index.v1+json,application/vnd.docker.distribution.manifest.list.v2+json,application/vnd.oci.image.manifest.v1+json,application/vnd.docker.distribution.manifest.v2+json"
m=json.loads(get("manifests/"+tag,A))
if "manifests" in m:
    d=[x["digest"] for x in m["manifests"] if x["platform"]["architecture"]=="amd64"][0]
    m=json.loads(get("manifests/"+d,A))
os.makedirs(out,exist_ok=True)
for l in m["layers"]:
    print(l["digest"][:20],l["size"]//1000000,"MB",flush=True)
    f="layer.tgz"; open(f,"wb").write(get("blobs/"+l["digest"]))
    import hashlib; assert hashlib.sha256(open(f,"rb").read()).hexdigest()==l["digest"][7:]
    subprocess.run(["tar","xf",f,"-C",out,"--no-same-owner"],check=False); os.remove(f)
