#!/bin/sh
# Tom redo (2026-12-21): the matched-16" process for one tom. Usage: run_tom.sh DRUM
set -e
D=$1; cd /home/claude/work/tomredo; O=/tmp/hf
python3 -I tools/full_refit.py /home/claude/work/kit79/resources/models/$D.json $O/r_$D.json $D
python3 -I tools/hf_prune2.py $O/r_$D.json $O/p_$D.json $D 40
python3 -I tools/attack_match.py $O/p_$D.json $O/pa_$D.json $D
python3 -I tools/noise_refit.py $O/pa_$D.json $O/final_$D.json $D
rm -f /tmp/_prune_$D.json /tmp/_am_$D.json /tmp/_nr_$D.json
echo done $D
