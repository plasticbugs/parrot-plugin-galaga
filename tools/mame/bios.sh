# tools/mame/bios.sh: sourced by the scripts that run MAME. bios_check asks
# MAME, headless, whether it can find the ColecoVision BIOS. It returns 0 if
# it can. If not, it returns 1 and sets bios_why to a few lines that say what
# is missing and what to do.
#
# MAME names the BIOS coleco.zip: a zip holding one file,
# 313_10031-4005_73108a.u2 (8,192 bytes, CRC 3aa93ef3). The kit can't include
# it, so bring your own copy. Put coleco.zip in a folder and name the folder
# in MAME_ROMPATH (MAME_ROMPATH=$HOME/mame/roms test/run.sh), or put it in
# MAME's own rompath (its mame.ini, or with no mame.ini, a roms folder in the
# folder you run from).
bios_want='MAME calls the ColecoVision BIOS coleco.zip, a zip holding 313_10031-4005_73108a.u2
(8,192 bytes, CRC 3aa93ef3). The kit can'"'"'t include it: use your own copy.'
bios_check() {
    bios_why=
    if ! command -v mame >/dev/null 2>&1; then
        bios_why="mame isn't installed (brew install mame)."
        return 1
    fi
    if SDL_VIDEODRIVER=dummy mame -verifyroms coleco ${MAME_ROMPATH:+-rompath "$MAME_ROMPATH"} \
            -video none -videodriver dummy -window -nomaximize -sound none \
            -nothrottle -skip_gameinfo -seconds_to_run 10 >/dev/null 2>&1; then
        return 0
    fi
    if [ -z "$MAME_ROMPATH" ]; then
        bios_why="MAME can't find the BIOS: MAME_ROMPATH isn't set, and it isn't in MAME's own rompath.
$bios_want
Put coleco.zip in a folder and run with MAME_ROMPATH=/path/to/that/folder."
    else
        case $MAME_ROMPATH in
            *\;*) where="MAME_ROMPATH is $MAME_ROMPATH, and none of its folders has it." ;;
            *) if [ ! -d "$MAME_ROMPATH" ]; then where="MAME_ROMPATH is $MAME_ROMPATH, which isn't a folder."
               elif [ -e "$MAME_ROMPATH/coleco.zip" ] || [ -d "$MAME_ROMPATH/coleco" ]; then
                   where="MAME_ROMPATH is $MAME_ROMPATH. Its coleco.zip is there, but the BIOS isn't in it."
               else where="MAME_ROMPATH is $MAME_ROMPATH, and there's no coleco.zip in it."; fi ;;
        esac
        bios_why="MAME can't find the BIOS. $where
$bios_want"
    fi
    return 1
}
