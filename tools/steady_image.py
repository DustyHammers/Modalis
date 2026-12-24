"""The 10" tom's stereo image held steady across velocity (Kris, 2026-12-24: the 8", which plays this model, "spreads
out either left or right or both" at lower velocities and moves to the centre at higher ones, panned left).

Its fitted model (TOM_970_Tom10in, locked) gives each tone its own left and right image: on its main tones (about
180-193 Hz) up to 83 degrees apart between the ears (the 12"-18" toms 2-6 degrees), and its stick attack and noise were
fitted per ear per layer, so the image moved with whichever tones and attack a velocity brought out (at Pan -0.44 the
attack from 5 dB right to 5 dB left). Baked here (tools/bake_kit.py STEADY_IMAGE; the port check reads the same): every
tone one centred image in both ears (uR = uL), the stick attack and the noise layer the same in both ears; the noise
keeps its own random sequence per ear. Pan then places it as any drum.

python3 tools/steady_image.py MODEL.json OUT.json"""
import json, sys


def steady(m):
    m = json.loads(json.dumps(m))
    m['stereo']['uR'] = [list(z) for z in m['stereo']['uL']]
    for a in m['articulations'].values():
        for l in a['layers']:
            if 'transient' in l: l['transient_r'] = json.loads(json.dumps(l['transient']))
            if 'noise' in l: l['noise_r'] = json.loads(json.dumps(l['noise']))
    return m


if __name__ == '__main__':
    json.dump(steady(json.load(open(sys.argv[1]))), open(sys.argv[2], 'w'))
