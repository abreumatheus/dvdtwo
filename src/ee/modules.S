.macro file name, path
.balign 64
.global \name
\name:
.incbin "\path"
.global \name\()_end
\name\()_end:
.endm
.section .data
file sound_irx, "sound.irx"
file sio2man_irx, "sio2man.irx"
file padman_irx, "padman.irx"
file rmman_irx, "rmman.irx"
file rmman2_irx, "rmman2.irx"
