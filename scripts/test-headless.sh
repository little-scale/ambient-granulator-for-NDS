#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
artifact_dir="$project_dir/build/headless-test"
mkdir -p "$artifact_dir"
rm -f "$artifact_dir"/*.png "$artifact_dir"/*.log

docker run --rm \
    --volume "$project_dir:/work" \
    --workdir /work \
    nds-locked-dev:latest \
    bash -lc '
        set -euo pipefail
        scripts/prepare-sample.sh
        make
        export DISPLAY=:99
        export SDL_AUDIODRIVER=dummy
        Xvfb :99 -screen 0 640x900x24 >build/headless-test/xvfb.log 2>&1 &
        xvfb_pid=$!
        trap '\''kill "$emulator_pid" "$xvfb_pid" 2>/dev/null || true'\'' EXIT
        sleep 1
        /usr/games/desmume-cli nds_granulator.nds >build/headless-test/emulator.log 2>&1 &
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

        xdotool windowfocus --sync "$window"
        xdotool keydown Right
        sleep 0.1
        xdotool keyup Right
        sleep 0.2
        scrot -a 0,0,640,900 build/headless-test/nav-right.png
        xdotool keydown Down
        sleep 0.1
        xdotool keyup Down
        sleep 0.2
        scrot -a 0,0,640,900 build/headless-test/nav-down.png
        xdotool keydown Left
        sleep 0.1
        xdotool keyup Left
        sleep 0.2
        scrot -a 0,0,640,900 build/headless-test/nav-left.png
        xdotool keydown q
        sleep 0.1
        xdotool keyup q
        sleep 0.2
        scrot -a 0,0,640,900 build/headless-test/freeze-on.png
        xdotool mousemove --window "$window" 80 288
        xdotool mousedown 1
        sleep 1.5
        xdotool mousemove --window "$window" 180 288
        sleep 1.5
        scrot -a 0,0,640,900 build/headless-test/touch-hold.png
        xdotool mouseup 1
        xdotool keydown w
        sleep 0.5
        scrot -a 0,0,640,900 build/headless-test/mic-recording.png
        xdotool keyup w
        sleep 0.3
        scrot -a 0,0,640,900 build/headless-test/mic-recorded.png

        test -s build/headless-test/boot.png
        test -s build/headless-test/later.png

        top_bg=$(convert build/headless-test/later.png -format "%[pixel:p{200,266}]" info:)
        bottom_bg=$(convert build/headless-test/later.png -format "%[pixel:p{200,458}]" info:)
        waveform=$(convert build/headless-test/later.png -format "%[pixel:p{200,546}]" info:)
        cursor=$(convert build/headless-test/later.png -format "%[pixel:p{320,500}]" info:)
        boundary_dash=$(convert build/headless-test/later.png -format "%[pixel:p{296,450}]" info:)
        boundary_gap=$(convert build/headless-test/later.png -format "%[pixel:p{296,454}]" info:)
        selected_bg=$(convert build/headless-test/later.png -format "%[pixel:p{264,266}]" info:)
        selected_glyph=$(convert build/headless-test/later.png -format "%[pixel:p{283,266}]" info:)
        nav_right=$(convert build/headless-test/nav-right.png -format "%[pixel:p{424,266}]" info:)
        nav_down=$(convert build/headless-test/nav-down.png -format "%[pixel:p{424,274}]" info:)
        nav_left=$(convert build/headless-test/nav-left.png -format "%[pixel:p{280,274}]" info:)
        freeze_old_o=$(convert build/headless-test/freeze-on.png -format "%[pixel:p{427,362}]" info:)
        freeze_on_o=$(convert build/headless-test/freeze-on.png -format "%[pixel:p{435,362}]" info:)
        held_cursor=$(convert build/headless-test/touch-hold.png -format "%[pixel:p{373,500}]" info:)
        mic_record_banner=$(convert build/headless-test/mic-recording.png -format "%[pixel:p{192,402}]" info:)
        mic_record_done=$(convert build/headless-test/mic-recorded.png -format "%[pixel:p{192,402}]" info:)
        mic_sample_label=$(convert build/headless-test/mic-recorded.png -format "%[pixel:p{257,258}]" info:)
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
        grain_high=$(read_hex_digit build/headless-test/touch-hold.png 417 258)
        grain_low=$(read_hex_digit build/headless-test/touch-hold.png 425 258)
        held_grain_count=$((grain_high * 16 + grain_low))
        case "$top_bg" in *255,255,255*) ;; *) echo "Unexpected settings-screen background: $top_bg" >&2; exit 1;; esac
        case "$bottom_bg" in *0,0,0*) ;; *) echo "Expected black waveform-screen background: $bottom_bg" >&2; exit 1;; esac
        case "$waveform" in *255,255,255*) ;; *) echo "Expected white waveform trace, got $waveform" >&2; exit 1;; esac
        case "$cursor" in *255,255,255*) ;; *) echo "Expected white playhead, got $cursor" >&2; exit 1;; esac
        case "$boundary_dash" in *255,255,255*) ;; *) echo "Expected white range dash, got $boundary_dash" >&2; exit 1;; esac
        case "$boundary_gap" in *0,0,0*) ;; *) echo "Expected black range gap, got $boundary_gap" >&2; exit 1;; esac
        case "$selected_bg" in *0,0,0*) ;; *) echo "Expected black selection block, got $selected_bg" >&2; exit 1;; esac
        case "$selected_glyph" in *255,255,255*) ;; *) echo "Expected white selected value, got $selected_glyph" >&2; exit 1;; esac
        case "$nav_right" in *0,0,0*) ;; *) echo "Right did not enter the second parameter column: $nav_right" >&2; exit 1;; esac
        case "$nav_down" in *0,0,0*) ;; *) echo "Down did not move within the second parameter column: $nav_down" >&2; exit 1;; esac
        case "$nav_left" in *0,0,0*) ;; *) echo "Left did not return to the first parameter column: $nav_left" >&2; exit 1;; esac
        case "$freeze_old_o" in *255,255,255*) ;; *) echo "L did not replace OFF with ON: $freeze_old_o" >&2; exit 1;; esac
        case "$freeze_on_o" in *0,0,0*) ;; *) echo "L did not draw the ON state: $freeze_on_o" >&2; exit 1;; esac
        case "$held_cursor" in *255,255,255*) ;; *) echo "Held stylus did not move the live position: $held_cursor" >&2; exit 1;; esac
        case "$mic_record_banner" in *0,0,0*) ;; *) echo "R did not show the recording banner: $mic_record_banner" >&2; exit 1;; esac
        case "$mic_record_done" in *255,255,255*) ;; *) echo "Recording banner remained after R release: $mic_record_done" >&2; exit 1;; esac
        case "$mic_sample_label" in *0,0,0*) ;; *) echo "R release did not activate the MIC sample: $mic_sample_label" >&2; exit 1;; esac
        if [ "$held_grain_count" -le 8 ]; then
            echo "Held stylus stopped after one burst: $held_grain_count grains" >&2
            exit 1
        fi
    '

printf 'Headless smoke test passed. Screenshots: %s\n' "$artifact_dir"
