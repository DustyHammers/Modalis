# Main snare refit: the copper's chain (round 7 v3e), five layers per articulation, the cross stick recorded. $1 = workspace
set -e
W=/home/claude/work; T=/home/claude/work/mainsn/tools; mkdir -p $1/wav $1/ana $1/models; cd $1
python3 -I $T/prep_main.py "/home/claude/untrusted/main_sn/Main SN Refit" wav
ls wav/*.wav | xargs -P 2 -n 1 python3 $W/pipeline.py > pipe.log 2>&1
python3 $W/copper/med/tools/build_models_n.py SNRE_MS1_main_on SNRE_MS2_main_off > bm.log 2>&1
for d in SNRE_MS1_main_on SNRE_MS2_main_off; do RST=0 W0=1 python3 $W/band_refit.py $d > br_$d.log 2>&1 & done; wait
python3 -c "
import json;p='models/SNRE_MS2_main_off.json';m=json.load(open(p))
for l in m['layers']: l['glide_g']=0.0
json.dump(m,open(p,'w'))"
for d in SNRE_MS1_main_on SNRE_MS2_main_off; do python3 $W/noise_match_v9.py $d > nm_$d.log 2>&1; done
for n in RIM_MS1_main_on_shot RIM_MS2_main_off_shot SIDE_MS1_main_on SIDE_MS2_main_off; do python3 $W/build_rim_gen.py $n 5 190.0 > rim_$n.log 2>&1; done
python3 $T/build_shared3.py SNRE_MS1_main_on RIM_MS1_main_on_shot SIDE_MS1_main_on SNRE_MS1_main_on_shared > sh.log
python3 $T/build_shared3.py SNRE_MS2_main_off RIM_MS2_main_off_shot SIDE_MS2_main_off SNRE_MS2_main_off_shared >> sh.log
python3 $W/rim_click_gen.py RIM_MS1_main_on_shot SNRE_MS1_main_on_shared > rc1.log 2>&1
python3 $W/rim_click_gen.py RIM_MS2_main_off_shot SNRE_MS2_main_off_shared > rc2.log 2>&1
ls models/*_shared.json | xargs -P 2 -n 1 python3 $W/transient_fit.py > tf.log 2>&1
mkdir -p final; cp models/SNRE_MS2_main_off_shared.json final/
python3 $W/copper/med/tools/hf_cap.py wav/SNRE_MS2_main_off_v1.wav final/SNRE_MS2_main_off_shared.json --noise > cap.log
python3 $W/copper/med/tools/add_wires.py final/SNRE_MS2_main_off_shared.json models/SNRE_MS1_main_on_shared.json final/SNRE_MS1_main_on_shared.json > aw.log
echo done
