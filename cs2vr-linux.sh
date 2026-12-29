#!/usr/bin/env bash
# CS2 in VR, on Linux.
#
#   bash cs2vr-linux.sh                    opens a window to pick from
#   bash cs2vr-linux.sh text               asks here in the terminal instead
#   bash cs2vr-linux.sh play de_dust2      a match; --mode competitive and so on, --no-bots
#   bash cs2vr-linux.sh join 192.168.1.20  any server with VAC off
#   bash cs2vr-linux.sh menu               CS2's own menu
#   bash cs2vr-linux.sh watch demo.dem     a demo
#   bash cs2vr-linux.sh check              what was found; starts nothing
#   bash cs2vr-linux.sh setup              the two steps in Steam, once more
#   bash cs2vr-linux.sh update on|off      look for a new version of the mod at every start
#
# Steam runs the Windows CS2 in Proton, and this file stands in CS2's launch options:
#
#   bash "/where/it/is/cs2vr-linux.sh" %command%
#
# There it does nothing but start what Steam would have started anyway, unless this window is
# waiting for a VR start. So CS2 started from Steam as usual has no mod in it.
#
# It changes nothing outside the mod's own folder, needs no password and no root, and
# downloads nothing. LINUX.md has the whole story.

set -u
usual_umask=$(umask)
umask 077                # what is typed here is nobody else's to read

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P) || exit 1
state="$here/settings/linux"
nl=$'\n'

say()  { printf '  %s\n' "$*"; }
stop() { printf '\n  STOP  %s\n\n' "$*"; exit 1; }

# --- what is on this computer --------------------------------------------------------------

# Without pgrep: Steam gives what it starts libraries of its own, and tools complain of them.
running() {     # one of these programs
    local file name want words
    for file in /proc/[0-9]*/comm; do
        name=
        { read -r name < "$file"; } 2>/dev/null
        for want in "$@"; do
            [[ "$name" == "$want" ]] || continue
            words=                      # one that has ended and is only still listed has none
            { IFS= read -r -d '' words < "${file%comm}cmdline"; } 2>/dev/null
            [[ -n "$words" ]] || continue
            # A CS2 that is only a server, from the private server kit, is not in the way.
            [[ "$name" == cs2* ]] && tr '\0' '\n' < "${file%comm}cmdline" 2>/dev/null | grep -qix -- '-dedicated' && continue
            return 0
        done
    done
    return 1
}

steam_folder() {
    local folder
    for folder in "${STEAM_COMPAT_CLIENT_INSTALL_PATH:-}" "$HOME/.steam/root" "$HOME/.steam/steam" \
                  "$HOME/.local/share/Steam" "$HOME/.steam/debian-installation"; do
        [[ -n "$folder" && -d "$folder/steamapps" ]] && { (cd -- "$folder" && pwd -P); return 0; }
    done
    return 1
}

# Where Steam has an app: every library, the main one first.
app_folder() {  # its number
    local steam library name
    steam=$(steam_folder) || return 1
    while IFS= read -r library; do
        [[ -f "$library/steamapps/appmanifest_$1.acf" ]] || continue
        name=$(sed -n 's/^[[:space:]]*"installdir"[[:space:]]*"\([^"]*\)".*$/\1/p' "$library/steamapps/appmanifest_$1.acf" | head -n 1)
        [[ -n "$name" && -d "$library/steamapps/common/$name" ]] && { printf '%s\n' "$library/steamapps/common/$name"; return 0; }
    done < <(printf '%s\n' "$steam"
             sed -n 's/^[[:space:]]*"path"[[:space:]]*"\([^"]*\)".*$/\1/p' "$steam/steamapps/libraryfolders.vdf" 2>/dev/null)
    return 1
}

# Proton shows the whole disk as drive Z.
in_proton() { local path="Z:$1"; printf '%s\n' "${path//\//\\}"; }

setting() { sed -n "s/^$1=//p" "$here/settings/cs2vr.ini" 2>/dev/null | tr -d '\r' | tail -n 1; }

# A file that is there whole or not at all.
put() { printf '%s\n' "${@:2}" > "$1.new" && mv -f -- "$1.new" "$1"; }

# --- the part that Steam starts ------------------------------------------------------------

from_steam() {
    mkdir -p "$state" 2>/dev/null
    put "$state/launch-option" "$here/cs2vr-linux.sh" 2>/dev/null

    # The window that asked for VR has to be open still. Otherwise this is an ordinary start.
    local lines=() asker=
    if [[ -f "$state/wanted" ]]; then
        mapfile -t lines < "$state/wanted"
        rm -f -- "$state/wanted"
        asker=${lines[0]:-}
    fi
    if [[ ! "$asker" =~ ^[0-9]+$ ]] || ! grep -qs cs2vr-linux "/proc/$asker/cmdline"; then umask "$usual_umask"; exec "$@"; fi

    local command=("$@") i exe=-1
    for i in "${!command[@]}"; do [[ "${command[$i],,}" == */cs2.exe ]] && exe=$i; done
    if (( exe < 0 )); then put "$state/refused" native; exit 1; fi

    local game=${command[$exe]%/game/*} steam steamvr
    steam=$(steam_folder); steamvr=$(app_folder 250820)

    # CS2 and what Steam gave it for the Linux desktop go; the mod's own starter comes.
    command=("${command[@]:0:$exe}" "$here/cs2vr.exe" "${lines[@]:2}" --cs2 "$(in_proton "$game")")
    # CachyOS has this: the processor at full speed for as long as the game runs.
    if command -v game-performance >/dev/null 2>&1 && [[ " $* " != *game-performance* ]]; then command=(game-performance "${command[@]}"); fi

    export CS2VR_STEAM="$steam" CS2VR_PASSWORD="${lines[1]:-}" CS2VR_STEAMVR=0
    running vrserver vrcompositor && CS2VR_STEAMVR=1

    # What Proton's container may see besides the home folder and the game.
    export PRESSURE_VESSEL_FILESYSTEMS_RW="$here:$steam${steamvr:+:$steamvr}${PRESSURE_VESSEL_FILESYSTEMS_RW:+:$PRESSURE_VESSEL_FILESYSTEMS_RW}"

    # The headset belongs to SteamVR while that runs. Where another program is the usual one for
    # OpenXR, or none is, this game gets SteamVR all the same.
    local usual="${XDG_CONFIG_HOME:-$HOME/.config}/openxr/1/active_runtime.json"
    if [[ -z "${XR_RUNTIME_JSON:-}" && -f "$steamvr/steamxr_linux64.json" ]] && ! grep -qis steamvr "$usual"; then
        export XR_RUNTIME_JSON="$steamvr/steamxr_linux64.json"
    fi

    # Set for all games by some, and wrong for this one: the window has to be bigger than the
    # monitor, and the Windows CS2 knows nothing of Wayland.
    unset PROTON_ENABLE_WAYLAND PROTON_USE_WAYLAND SDL_VIDEODRIVER SDL_VIDEO_DRIVER

    rm -f -- "$state/orders.txt"
    : > "$state/last-start.txt"
    : > "$state/proton.txt"
    put "$state/running" $$
    umask "$usual_umask"
    "${command[@]}" < /dev/null >> "$state/last-start.txt" 2> "$state/proton.txt"
    local result=$?
    rm -f -- "$state/running"
    exit $result
}

if (( $# )); then
    case "$1" in play|join|menu|watch|check|setup|update|text|state|help|-h|--help) ;; *) from_steam "$@" ;; esac
fi

# --- the part that the player starts -------------------------------------------------------

steps() {
    cat <<EOF

  Two steps in Steam, once. Right-click Counter-Strike 2, then Properties.

  1  Compatibility: tick the box that forces a compatibility tool, and pick $1.
     Steam then downloads the Windows half of CS2, about 1.7 GB. The rest stays as it is.

  2  General, Launch options: paste this line, all of it. If something is there already, put
     your own words in front of the line, without their %command%.

     bash "$here/cs2vr-linux.sh" %command%

  For normal matches untick the box in step 1 again. Steam fetches the Linux half, about 1.2 GB.
  The line may stay: it does nothing unless you start VR from here.

EOF
}

proton_to_pick() {
    if compgen -G '/usr/share/steam/compatibilitytools.d/proton-cachyos*' >/dev/null; then echo 'proton-cachyos, or Proton 11.0'; else echo 'Proton 11.0'; fi
}

ask() { local answer; printf '%s' "$1" >&2; IFS= read -r answer || exit 1; printf '%s\n' "$answer"; }

# The same modes and maps as in cs2vr.exe; tests/linux/run.sh compares the two.
usual_maps="de_dust2 de_mirage de_inferno de_nuke de_ancient de_anubis de_train de_overpass de_vertigo de_cache de_cbble de_ancient_night cs_office cs_italy"
modes=(casual competitive wingman deathmatch armsrace practice range stillbots)
titles=("Casual" "Competitive" "Wingman" "Deathmatch" "Arms Race" "Practice" "Practice range" "Still bots")
maps_of() {
    case "$1" in
    wingman)  echo "de_inferno de_nuke de_overpass de_vertigo de_cbble de_debris de_eldorado de_poseidon" ;;
    armsrace) echo "ar_baggage ar_shoots ar_pool_day ar_shoots_night" ;;
    range)    echo "de_dust2" ;;
    *)        echo "$usual_maps" ;;
    esac
}

password=
arguments=()
ask_what() {
    local pick i maps map server last
    printf '  What would you like to start?\n\n    1  A match with bots\n    2  Join a server with VAC off\n    3  CS2'"'"'s own menu\n\n'
    pick=$(ask '  A number (Enter for 1): ') || exit 1
    case "${pick:-1}" in
    1)
        printf '\n  Which game mode?\n\n'
        for i in "${!modes[@]}"; do printf '    %d  %s\n' $((i + 1)) "${titles[$i]}"; done
        pick=$(ask "$nl  A number (Enter for Casual): ") || exit 1
        [[ "$pick" =~ ^[1-8]$ ]] || pick=1
        local mode=${modes[$((pick - 1))]}
        read -r -a maps <<< "$(maps_of "$mode")"
        # The range is a room of its own, with nobody in it.
        if [[ "$mode" == range ]]; then arguments=(play "${maps[0]}" --mode range); return; fi
        printf '\n  Which map?\n\n'
        for i in "${!maps[@]}"; do printf '    %2d  %s\n' $((i + 1)) "${maps[$i]}"; done
        pick=$(ask "$nl  A number or a map name (Enter for ${maps[0]}): ") || exit 1
        map=${pick:-${maps[0]}}
        [[ "$map" =~ ^[0-9]{1,2}$ ]] && (( 10#$map >= 1 && 10#$map <= ${#maps[@]} )) && map=${maps[$((10#$map - 1))]}
        arguments=(play "$map" --mode "$mode")
        [[ "$mode" == stillbots ]] && return
        last=yes; [[ "$(setting bots)" == 0 ]] && last=no
        pick=$(ask "$nl  Bots? y or n (Enter for $last): ") || exit 1
        case "${pick:-$last}" in [nN]*) arguments+=(--no-bots) ;; *) arguments+=(--bots) ;; esac ;;
    2)
        last=$(setting server)
        server=$(ask "$nl  The server's address, like 192.168.1.20 or 192.168.1.20:27015${last:+$nl  (Enter for $last)}: ") || exit 1
        arguments=(join "${server:-$last}") ;;
    3) arguments=(menu) ;;
    *) stop "That was none of the three." ;;
    esac
}

look_around() {
    [[ -f "$here/cs2vr.exe" && -f "$here/hook/x64/AfxHookSource2.dll" ]] || stop "The mod is not whole. Unzip all of it, and keep this file where it was."
    local bad='["$`:\\]'
    [[ "$here" =~ $bad ]] && stop "Move the mod to a folder without quotes, colons, dollar signs or backslashes in its name: Steam cannot use this one."
    steam=$(steam_folder) || {
        if [[ -d "$HOME/.var/app/com.valvesoftware.Steam" || -d "$HOME/snap/steam" ]]; then
            stop "Your Steam comes from Flatpak or Snap, and SteamVR is not supported in those. Install Steam from your Linux's own packages."
        fi
        stop "Steam was not found. Install it from your Linux's own packages, sign in and install CS2 and SteamVR."
    }
    game=$(app_folder 730) || stop "CS2 is not installed in Steam."
    steamvr=$(app_folder 250820) || steamvr=
    windows=no; [[ -f "$game/game/bin/win64/cs2.exe" ]] && windows=yes
    option=no; [[ "$(cat "$state/launch-option" 2>/dev/null)" == "$here/cs2vr-linux.sh" ]] && option=yes
    vr=no; running vrserver vrcompositor && vr=yes
}

cleanup() { [[ -f "$state/wanted" ]] && [[ "$(head -n 1 "$state/wanted")" == "$$" ]] && rm -f -- "$state/wanted"; }

# This may be what starts Steam itself, so it gets nothing of ours.
call_steam() { (umask "$usual_umask"; steam "$1" >/dev/null 2>&1 &); }

wait_for_steamvr() {
    [[ "$vr" == yes ]] && return
    [[ -n "$steamvr" ]] || stop "SteamVR is not installed. Install it in Steam and start it once."
    command -v steam >/dev/null 2>&1 || stop "There is no steam command. Install Steam from your Linux's own packages."
    say "SteamVR is not running. Starting it."
    call_steam steam://rungameid/250820
    local i
    for (( i = 0; i < 120; i++ )); do running vrserver && break; sleep 1; done
    running vrserver || stop "SteamVR did not start. Get the headset going in SteamVR first, then run this again."
    if [[ ! -t 0 ]]; then say "Switch on the headset and both controllers. CS2 starts in 20 seconds."; sleep "${CS2VR_TEST_WAIT:-20}"; return; fi
    ask "  Turn on the headset and both controllers. Press Enter when SteamVR shows them: " >/dev/null || exit 1
}

start() {
    mkdir -p "$state" || stop "Cannot write to $here. Unzip the mod somewhere in your home folder."
    put "$state/test" ok 2>/dev/null || stop "Cannot write to $here. Unzip the mod somewhere in your home folder."
    rm -f -- "$state/test" "$state/refused"
    running cs2 cs2.exe && stop "CS2 is running. Close it first."
    if [[ "$windows" == no || "$option" == no ]]; then
        steps "$(proton_to_pick)"
        [[ -t 0 ]] || stop "There are two steps to do in Steam first."
        ask "  Press Enter when both are done and Steam has downloaded it: " >/dev/null || exit 1
        look_around
        [[ "$windows" == yes ]] || stop "The Windows CS2 is not there yet. Look at step 1 again, and at Steam's downloads."
    fi
    wait_for_steamvr
    command -v steam >/dev/null 2>&1 || stop "There is no steam command. Install Steam from your Linux's own packages."

    trap cleanup EXIT
    trap 'exit 130' INT TERM HUP
    : > "$state/last-start.txt"
    : > "$state/proton.txt"
    put "$state/wanted" $$ "$password" "${arguments[@]}"
    printf '\n'
    say "Asking Steam to start CS2. It may prepare shaders first, and that can take minutes."
    call_steam steam://rungameid/730

    local waited=0 taken=0
    while [[ ! -f "$state/running" ]]; do
        [[ -f "$state/refused" ]] && { rm -f -- "$state/refused"; steps "$(proton_to_pick)"; stop "Steam started the Linux CS2, and the mod needs the Windows one. Look at step 1."; }
        if [[ -f "$state/wanted" ]] && running cs2 cs2.exe; then
            cleanup; steps "$(proton_to_pick)"; stop "CS2 started without the mod. Close it and look at step 2."
        fi
        # Taken by Steam and over again already: what it said is all there is to show.
        [[ ! -f "$state/wanted" ]] && (( ++taken > 5 )) && break
        sleep 1
        (( ++waited == 60 )) && say "Still waiting for Steam. If it asks something, answer it there. Ctrl+C gives up."
    done
    follow
}

follow() {
    local game_pid line reader
    game_pid=$(cat "$state/running" 2>/dev/null)
    # sed -u hands on every line at once, also to the window, which is not a terminal.
    if [[ "$game_pid" =~ ^[0-9]+$ ]]; then tail -n +1 -f --pid="$game_pid" "$state/last-start.txt" 2>/dev/null | sed -u 's/\r$//' &
    else game_pid=0; sed 's/\r$//' "$state/last-start.txt" & fi
    reader=$!
    if [[ -t 0 ]]; then
        cat <<'EOF'
  While the game runs, this window is the remote control:

    r  put the picture back in the headset
    s  stop the headset session, leave the game running
    q  leave the game running and close this window
    anything else goes to CS2's console

EOF
    fi
    while (( game_pid )) && kill -0 "$game_pid" 2>/dev/null && [[ -f "$state/running" ]]; do
        if [[ ! -t 0 ]]; then sleep 1; continue; fi
        line=
        IFS= read -r -t 1 line || continue
        case "$line" in
        '')  ;;
        r|R) put "$state/orders.txt" 'mirv_vr_xr start' ;;
        s|S) put "$state/orders.txt" 'mirv_vr_xr stop' ;;
        q|Q) kill "$reader" 2>/dev/null; exit 0 ;;
        *)   put "$state/orders.txt" "$line" ;;
        esac
    done
    wait "$reader" 2>/dev/null
    if ! grep -q 'cs2vr' "$state/last-start.txt"; then
        printf '\n'; say "Proton did not get as far as the mod. Its last words:"; tail -n 8 "$state/proton.txt" | tr -d '\r' | sed 's/^/    /'
    fi
    printf '\n'; say "Done. For a bug report: $game/game/csgo/console.log and the folder $state."
}

printf 'cs2vr for Linux%s\n\n' "$(sed -n '1s/^cs2vr */ /p' "$here/files.txt" 2>/dev/null | tr -d '\r')"

case "${1:-}" in
help|-h|--help) sed -n '2,12s/^# \{0,1\}//p' "${BASH_SOURCE[0]}"; exit 0 ;;
update)
    case "${2:-}" in on) want=1 ;; off) want=0 ;; *) stop "bash cs2vr-linux.sh update on, or update off. With on, the mod looks at every start." ;; esac
    mkdir -p "$here/settings"
    ini="$here/settings/cs2vr.ini"
    if ! { { grep -vs '^autoUpdate=' "$ini" | tr -d '\r'; echo "autoUpdate=$want"; } > "$ini.new" && mv -f -- "$ini.new" "$ini"; }; then stop "Could not write the setting."; fi
    say "Looking for a new version at every start is $2."; exit 0 ;;
esac

# The window, where there is a screen, and Python to run it. Without a browser it is asked here.
if (( $# == 0 )) && [[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}${CS2VR_TEST_WINDOW:-}" && -f "$here/window/starter.py" ]] && command -v python3 >/dev/null 2>&1; then
    result=0
    (umask "$usual_umask"; exec python3 "$here/window/starter.py") || result=$?
    (( result == 3 )) || exit "$result"
    say "No browser could be opened, so it is asked here."
fi
[[ "${1:-}" == text ]] && shift

look_around
if [[ "${1:-}" == state ]]; then      # for window/starter.py
    printf 'windows %s\noption %s\ntool %s\nline bash "%s" %%command%%\ngame %s\n' "$windows" "$option" "$(proton_to_pick)" "$here/cs2vr-linux.sh" "$game"; exit 0
fi
if [[ "${1:-}" == setup ]]; then steps "$(proton_to_pick)"; exit 0; fi

say "Steam      $steam"
say "CS2        $game"
say "           $([[ "$windows" == yes ]] && echo 'the Windows one is there' || echo 'only the Linux one: step 1 is still to do')"
say "SteamVR    ${steamvr:-NOT INSTALLED}$([[ "$vr" == yes ]] && echo '  (running)' || echo '  (not running)')"
say "Launch options  $([[ "$option" == yes ]] && echo 'seen' || echo 'not seen yet: step 2')"
printf '\n'
[[ "${1:-}" == check ]] && exit 0

if (( $# )); then
    arguments=("$@")
    if [[ "$1" == watch && -n "${2:-}" ]]; then
        [[ -f "$2" ]] || stop "There is no demo $2."
        arguments[1]=$(in_proton "$(cd -- "$(dirname -- "$2")" && pwd -P)/$(basename -- "$2")")
    fi
else
    ask_what
fi

for argument in "${arguments[@]}"; do [[ "$argument" == *"$nl"* ]] && stop "That does not look right."; done
if [[ "${arguments[0]}" == join ]]; then
    [[ "${arguments[1]:-}" =~ ^[A-Za-z0-9.-]+(:[0-9]{1,5})?$ ]] || stop "That does not look like a server address."
    if [[ -n "${CS2VR_PASSWORD:-}" ]]; then password=$CS2VR_PASSWORD     # from the window
    elif [[ -t 0 ]]; then IFS= read -r -s -p '  Password (Enter for none): ' password || exit 1; printf '\n'; fi
    [[ "$password" =~ ^([A-Za-z0-9_.][A-Za-z0-9_.-]{0,63})?$ ]] || stop "The password can only have letters, digits, dots, dashes and underscores."
elif [[ "${arguments[0]}" == play ]]; then
    [[ "${arguments[1]:-}" =~ ^[A-Za-z0-9_/-]+$ ]] || stop "That does not look like a map name."
fi

start
