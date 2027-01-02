#!/bin/sh
# Renders the example guitar through each pedal (amp: the NAM example capture,
# cab: a rough filter cab), so the pedals can be heard without a DAW.
#
#   scripts/render-pedals.sh [amp.nam] [cab.wav]
#
# Writes build/renders/NN-name.wav and prints the levels of each.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
render="$root/build/dsg_render"
input="$root/external/NeuralAmpModelerCore/example_audio/input.wav"
amp=${1:-"$root/external/NeuralAmpModelerCore/example_models/wavenet_a1_standard.nam"}
cab=${2:-simple}
out="$root/build/renders"
mkdir -p "$out"

run() {
    name=$1
    shift
    echo "== $name"
    "$render" --in "$input" --loop 4 --amp "$amp" --cab "$cab" --out "$out/$name.wav" "$@" | grep -E "Output|Latency"
}

run 00-no-pedals
run 01-compressor --pedal compressor
run 02-boost --pedal boost
run 03-overdrive --pedal overdrive --set od_drive=6
run 04-overdrive-as-boost --pedal overdrive --set od_drive=1 --set od_level=6 --set od_tone=6
run 05-distortion --pedal distortion
run 06-fuzz --pedal fuzz
run 07-wah-auto --pedal wah --set wah_mode=1 --set wah_position=10
run 08-wah-half --pedal wah
run 09-gate --pedal gate --set xgate_threshold=-45
run 10-chorus --pedal chorus
run 11-phaser --pedal phaser
run 12-flanger --pedal flanger
run 13-tremolo --pedal tremolo
run 14-tremolo-pan --pedal tremolo --set trem_stereo=1
run 15-vibrato --pedal vibrato
run 16-digital-delay --pedal digitalDelay
run 17-digital-delay-pingpong --pedal digitalDelay --set delay_pingpong=1 --set delay_feedback=50
run 18-tape-delay --pedal tapeDelay --set tape_wow=6
run 19-reverb-room --pedal reverb --set reverb_mode=0 --set reverb_decay=1.2 --set reverb_mix=30
run 20-reverb-hall --pedal reverb --set reverb_mode=1 --set reverb_decay=4 --set reverb_mix=40
run 21-reverb-plate --pedal reverb --set reverb_mode=2 --set reverb_decay=2.5 --set reverb_mix=35
run 22-graphic-eq --pedal graphicEq --set geq_800=6 --set geq_3200=-4
run 23-ambient --pedal chorus --set chorus_rate=0.5 --set chorus_mix=40 \
    --pedal digitalDelay --set delay_time=450 --set delay_feedback=35 --set delay_mix=25 \
    --pedal reverb --set reverb_decay=6 --set reverb_predelay=30 --set reverb_mix=35
run 24-reverb-reverse --pedal reverb --set reverb_mode=5 --set reverb_decay=2.5 --set reverb_mix=45
run 25-reverb-flerb --pedal reverb --set reverb_mode=6 --set reverb_decay=4 --set reverb_mix=40
run 26-reverb-echo --pedal reverb --set reverb_mode=7 --set reverb_decay=3 --set reverb_mix=35
run 27-sphinx --pedal transparentDrive --set sphinx_gain=5
run 28-old-tom --pedal analogDelay --set oldtom_depth=5
run 29-snarl --pedal envelopeFilter
run 30-meow --pedal optoFilter
run 31-stalk --pedal attackDecay --set stalk_attack=400
run 32-slink --pedal dropTune --set slink_semitones=-2
run 33-shadow --pedal doubler

echo "Renders in $out"
