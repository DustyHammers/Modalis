# the rest of the SP snare chain for one variant folder ($1), medium tuning, f_main 211 Hz
set -e
cd /home/claude/work/copper/med/$1
for d in SNRE_CM1_copperM_on SNRE_CM2_copperM_off; do python3 /home/claude/work/noise_match_v9.py $d > nm_$d.log 2>&1; done
python3 /home/claude/work/build_rim_gen.py RIM_CM1_copperM_on_shot 1 211.0 > rim1.log 2>&1
python3 /home/claude/work/build_rim_gen.py RIM_CM2_copperM_off_shot 1 211.0 > rim2.log 2>&1
python3 /home/claude/work/build_shared_gen.py SNRE_CM1_copperM_on RIM_CM1_copperM_on_shot SNRE_CM1_copperM_on_shared > sh1.log 2>&1
python3 /home/claude/work/build_shared_gen.py SNRE_CM2_copperM_off RIM_CM2_copperM_off_shot SNRE_CM2_copperM_off_shared > sh2.log 2>&1
python3 /home/claude/work/rim_click_gen.py RIM_CM1_copperM_on_shot SNRE_CM1_copperM_on_shared > rc1.log 2>&1
python3 /home/claude/work/rim_click_gen.py RIM_CM2_copperM_off_shot SNRE_CM2_copperM_off_shared > rc2.log 2>&1
ls models/*_shared.json | xargs -P 2 -n 1 python3 /home/claude/work/transient_fit.py > tf.log 2>&1
for n in SNRE_CM1_copperM_on_shared SNRE_CM2_copperM_off_shared; do python3 ../tools/derive_arts2.py models/$n.json > da_$n.log 2>&1; done
echo done $1
