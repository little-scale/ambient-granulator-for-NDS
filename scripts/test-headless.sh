#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
artifact_dir="$project_dir/build/headless-test"
mkdir -p "$artifact_dir"
rm -f "$artifact_dir"/*.png "$artifact_dir"/*.log "$artifact_dir/audio.raw"

docker run --rm \
    --volume "$project_dir:/work" \
    --workdir /work \
    nds-locked-dev:latest \
    bash -lc '
        set -euo pipefail
        scripts/prepare-sample.sh
        make
        mkdir -p build/headless-test
        export DISPLAY=:99
        export SDL_AUDIODRIVER=dummy
        Xvfb :99 -screen 0 640x900x24 >build/headless-test/xvfb.log 2>&1 &
        xvfb_pid=$!
        emulator_pid=""
        trap '\''kill "$emulator_pid" "$xvfb_pid" 2>/dev/null || true'\'' EXIT
        sleep 1
        mkdir -p build/headless-test
        /usr/games/desmume-cli --auto-pause=0 --nojoy=1 nds_granulator.nds \
            >build/headless-test/emulator.log 2>&1 &
        emulator_pid=$!

        window=""
        for _ in $(seq 1 40); do
            window=$(xdotool search --onlyvisible --name "DeSmuME" 2>/dev/null | head -n 1 || true)
            if [ -n "$window" ]; then break; fi
            sleep 0.25
        done
        if [ -z "$window" ]; then
            echo "DeSmuME did not create a visible window" >&2
            exit 1
        fi
        sleep 2
        scrot -a 0,0,640,900 build/headless-test/boot.png
        sleep 1
        scrot -a 0,0,640,900 build/headless-test/later.png

        test -s build/headless-test/boot.png
        test -s build/headless-test/later.png

        read_hex_digit() {
            convert "$1" -crop "5x7+$2+$3" -depth 8 gray:- | perl -e '\''
                local $/;
                my @pixels = unpack("C*", <STDIN>);
                my @font = (
                    [14,17,19,21,25,17,14], [4,12,4,4,4,4,14],
                    [14,17,1,2,4,8,31], [30,1,1,14,1,1,30],
                    [2,6,10,18,31,2,2], [31,16,16,30,1,1,30],
                    [14,16,16,30,17,17,14], [31,1,2,4,8,8,8],
                    [14,17,17,14,17,17,14], [14,17,17,15,1,1,14],
                    [14,17,17,31,17,17,17], [30,17,17,30,17,17,30],
                    [14,17,16,16,16,17,14], [30,17,17,17,17,17,30],
                    [31,16,16,30,16,16,31], [31,16,16,30,16,16,16]
                );
                my @rows;
                for my $y (0 .. 6) {
                    my $row = 0;
                    for my $x (0 .. 4) {
                        $row |= 1 << (4 - $x) if $pixels[$y * 5 + $x] < 128;
                    }
                    push @rows, $row;
                }
                for my $digit (0 .. 15) {
                    if (join(",", @rows) eq join(",", @{$font[$digit]})) {
                        print $digit;
                        exit 0;
                    }
                }
                exit 1;
            '\''
        }
        position_high=$(read_hex_digit build/headless-test/later.png 273 370)
        position_low=$(read_hex_digit build/headless-test/later.png 281 370)
        startup_position=$((position_high * 16 + position_low))
        cursor_x=$((192 + startup_position))
        boundary_x=$((cursor_x - 24))
        top_bg=$(convert build/headless-test/later.png -format "%[pixel:p{200,266}]" info:)
        bottom_bg=$(convert build/headless-test/later.png -format "%[pixel:p{200,458}]" info:)
        waveform=$(convert build/headless-test/later.png -format "%[pixel:p{200,546}]" info:)
        cursor=$(convert build/headless-test/later.png -format "%[pixel:p{$cursor_x,500}]" info:)
        boundary_dash=$(convert build/headless-test/later.png -format "%[pixel:p{$boundary_x,466}]" info:)
        boundary_gap=$(convert build/headless-test/later.png -format "%[pixel:p{$boundary_x,470}]" info:)
        selected_bg=$(convert build/headless-test/later.png -format "%[pixel:p{264,266}]" info:)
        selected_glyph=$(convert build/headless-test/later.png -format "%[pixel:p{283,266}]" info:)
        boot_grain_high=$(read_hex_digit build/headless-test/later.png 417 258)
        boot_grain_low=$(read_hex_digit build/headless-test/later.png 425 258)
        boot_grain_count=$((boot_grain_high * 16 + boot_grain_low))
        if [ "$startup_position" -lt 64 ] || [ "$startup_position" -gt 191 ]; then
            echo "Startup position outside middle 50%: $startup_position" >&2
            exit 1
        fi
        if [ "$boot_grain_count" -ne 4 ]; then
            echo "Startup burst launched $boot_grain_count grains instead of 4" >&2
            exit 1
        fi
        case "$top_bg" in *255,255,255*) ;; *) echo "Unexpected settings-screen background: $top_bg" >&2; exit 1;; esac
        case "$bottom_bg" in *0,0,0*) ;; *) echo "Expected black waveform-screen background: $bottom_bg" >&2; exit 1;; esac
        case "$waveform" in *255,255,255*) ;; *) echo "Expected white waveform trace, got $waveform" >&2; exit 1;; esac
        case "$cursor" in *255,255,255*) ;; *) echo "Expected white playhead, got $cursor" >&2; exit 1;; esac
        case "$boundary_dash" in *255,255,255*) ;; *) echo "Expected white range dash, got $boundary_dash" >&2; exit 1;; esac
        case "$boundary_gap" in *0,0,0*) ;; *) echo "Expected black range gap, got $boundary_gap" >&2; exit 1;; esac
        case "$selected_bg" in *0,0,0*) ;; *) echo "Expected black selection block, got $selected_bg" >&2; exit 1;; esac
        case "$selected_glyph" in *255,255,255*) ;; *) echo "Expected white selected value, got $selected_glyph" >&2; exit 1;; esac
    '

printf 'Headless smoke test passed. Screenshots: %s\n' "$artifact_dir"
