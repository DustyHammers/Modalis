#!/bin/sh
# New drums (2026-12-21): the tom refit's chain, from an empty model. Usage: run_new.sh DRUM F0 [NLO]
set -e
D=$1; F=$2; export NLO=${3:-180}; export WHITE=${WHITE:-40}; FC=${4:-40}; FP=${5:-0}; cd /home/claude/work/newdrums; O=models
python3 -I tools/skeleton.py /home/claude/work/kit79/resources/models/TOM_975_Floor16in.json $O/s_$D.json $D $F
python3 -I tools/full_refit.py $O/s_$D.json $O/r_$D.json $D
python3 -I tools/hf_prune2.py $O/r_$D.json $O/p_$D.json $D $FC $FP
python3 -I tools/attack_fit.py $O/p_$D.json $O/pa_$D.json $D
python3 -I tools/noise_refit.py $O/pa_$D.json $O/final_$D.json $D
rm -f /tmp/_prune_$D.json /tmp/_af_$D.json /tmp/_nr_$D.json
echo done $D
