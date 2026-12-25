# Built from your own copy of the game by tools/build_wii.sh.
    .section .rodata
    .macro blob name, file
    .balign 32
    .global \name
\name:
    .incbin "\file"
    .global \name\()_end
\name\()_end:
    .balign 32
    .endm
    blob data_art, "art.bin"
    blob data_levels, "levels.bin"
    blob data_replays, "replays.bin"
    blob data_sounds, "sounds.bin"
