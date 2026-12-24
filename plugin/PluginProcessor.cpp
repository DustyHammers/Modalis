#include "PluginProcessor.h"

#include "BinaryData.h"
#include "PackedBake.h"
#include "PluginEditor.h"

#include "SessionState.h" // Cymbalis's saved-state fall-backs (third_party/cymbalis/shared/cymbal)
#include <cmath>

using namespace tympanis;

namespace
{
constexpr int kStateVersion = 1;
// Velocity Sensitivity (as Cymbalis): the velocity the drum plays is vf + s (v - vf), v the
// note's velocity / 127, s the drum's Velocity Sensitivity. At 100 % the model's own response;
// lower, the dynamics narrow toward velocity 100; at 0 % every hit plays at velocity 100.
constexpr float kVelocityFloor = 100.0f / 127.0f;
// Lug Detune (Kris, 2026-11-27): at 1 on the toms and snares, 40 % RMS tension error between lugs
// (the engine's 8; its 1 is the prototype's 5 %) with the full character (Drum::setLugCharacter);
// the octobans and the gong drum get half of it; the bass drums none.
constexpr double kLugDetuneScale = 8.0;
// The copper snare's Wire Tension range (Drum::setWireRange; Kris, 2026-12-13, sweep B): the knob's
// t at s = 0, 1/24 .. 1 on the range's curve, spaced so each step changes the sound alike (the
// copper's tension3_build.py: band levels of a hard and a medium head hit in four windows, mean |dB|).
// The model as fitted (s 0.5) falls at t 0.237. On the knob's steps (0.001): it plays the fit exactly there.
// CALFTONE on the copper with its wires on: how far the wires follow the head's change near each band (Drum::setCalfWireSplit)
constexpr double kCopperCalfLocal = 0.5;
// The copper snare's rim shot with the wires on: the stick on the steel hoop (Drum::setRimContact; Kris, 2026-12-15,
// render F): the contact's time at full velocity (s) and the stick's crack (dB)
constexpr double kCopperRimTau = 68e-6, kCopperRimCrackDb = 6.0;
// The copper snare's rim shots' two ring caps (s; Kris 2026-12-13 cap C, 25 % longer with faux stereo 2026-12-23)
constexpr double kCopperRingCap865 = 2.26, kCopperRingCap994 = 2.10;
const std::vector<double> kCopperRangeT { 0.000, 0.042, 0.078, 0.110, 0.137, 0.161, 0.181, 0.198, 0.211, 0.222, 0.230, 0.235, 0.237, 0.245, 0.265, 0.297, 0.341, 0.397, 0.466, 0.546, 0.638, 0.735, 0.829, 0.918, 1.000 };
// The Snare's Wire Tension (Kris, 2026-12-22, sweep S32; tools/fit/new_drums/snare_wires.py, the reference): the default
// (kSnareWireDefault) plays the wires-on model as fitted (no wire sustain stretch), its R noise partly L's
// (kSnareShare*). Tight side (0 .. the default, a short travel): the copper's range toward a little tighter, its t -> s
// table (s 0 .. 0.5, the Snare's snare_tension_build.py steps) squeezed into it, the anchors' loose end kSnareRangeLooseDb /
// kSnareRangeKept as tested. Loose side: the wires hitting the head (Drum::setWireContact), toward its target (the
// wires-off recordings on the wires-on slots, baked as snare1's wire_target; variant K, Kris 2026-12-23): the wires come up
// 6 dB against the head and ring longer, their tone kept, the head halfway toward the target. V3 (Kris 2026-12-23): the head all the
// way to the target (its long rings capped at the bake), the wires' noise split at the head's range (below 1 .. 3 kHz it gives way to
// the target's as they loosen; the rattle above at the default's balance), each hit's level held at the default's (snareContact).
constexpr double kSnareWireDefault = 0.15, kSnareRangeLooseDb = 7.0, kSnareRangeKept = 0.3;
constexpr double kSnareShareRho0 = 0.9, kSnareShareRho1 = 0.03, kSnareShareTau = 0.01, kSnareShareRhoB = 1.0;
const std::vector<double> kSnareTightT0 { 0.000, 0.057, 0.108, 0.153, 0.193, 0.229, 0.259, 0.284, 0.305, 0.322, 0.335, 0.343, 0.348 };
const Drum::WireContact& snareContact()
{
    static const Drum::WireContact c = [] {
        Drum::WireContact w;
        w.v0 = kSnareWireDefault;
        w.hnorm = 0.6031914558466835;   // snare_wires.py: the head's low tones' peak at full velocity (the model as now)
        w.headU = 1.0;    // V3: the head all the way to the target (its long rings capped at the wires-off drum's, the bake)
        w.xdb = 0.0;      // V3: the rattle doesn't rise against the head
        w.split = true;   // V3: the wires' noise split at the head's range (1 .. 3 kHz)
        for (int i = 0; i < 7; ++i) w.vels.push_back(1 - i / 6.0);
        for (int i = 0; i <= 10; ++i) w.Ls.push_back(i / 10.0);
        // k (snare_wires.py table, V3): the rattle's energy over the tones' at the default's, per articulation
        const std::array<std::vector<double>, kNumArts> k { {
        // head: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0997, 1.2133, 1.3006, 1.4012, 1.5214, 1.7335, 1.9258, 2.272, 2.5714, 2.5589,
            1, 1.0208, 1.0411, 1.0674, 1.1087, 1.1632, 1.2339, 1.3608, 1.4681, 1.5565, 1.5956,
            1, 0.99799, 0.99195, 0.99228, 1.0228, 1.0529, 1.1064, 1.2124, 1.3225, 1.4414, 1.4869,
            1, 1.0238, 1.0577, 1.108, 1.1901, 1.255, 1.3405, 1.4723, 1.661, 1.8227, 1.8978,
            1, 1.048, 1.1361, 1.218, 1.2973, 1.4085, 1.5205, 1.662, 1.9082, 2.1034, 2.135,
            1, 1.1813, 1.269, 1.3693, 1.533, 1.7447, 2.1425, 2.6556, 3.1848, 4.2958, 4.4405,
            1, 1.164, 1.322, 1.4173, 1.5926, 1.6848, 1.8942, 2.1133, 2.8003, 3.4373, 3.3746,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.1498, 1.3376, 1.4836, 1.7256, 1.9031, 2.3589, 2.7492, 3.307, 3.8094, 4.0191,
            1, 0.9634, 0.9437, 0.93573, 0.9396, 0.95341, 0.968, 1.0141, 1.0291, 1.2378, 1.1564,
            1, 0.94679, 0.91968, 0.84191, 0.86528, 0.87446, 0.89066, 0.90831, 1.0162, 1.1038, 1.1211,
            1, 0.9558, 0.93406, 0.93066, 0.86781, 0.84789, 0.83043, 0.85102, 0.85847, 0.90248, 0.9106,
            1, 0.95507, 0.94244, 0.86227, 0.926, 0.88833, 0.90166, 1.0196, 1.0774, 1.1256, 1.2304,
            1, 0.95538, 0.92957, 0.9108, 0.89864, 0.86584, 0.81846, 0.83196, 0.82197, 0.85531, 0.87274,
            1, 0.96492, 0.92706, 0.90363, 0.90553, 0.92898, 0.9131, 0.97401, 1.0609, 1.1347, 1.1628,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.93187, 0.8666, 0.84901, 0.86241, 0.78854, 0.77898, 0.67137, 0.65612, 0.62596, 0.57649,
            1, 0.88388, 0.78448, 0.69127, 0.66013, 0.61639, 0.53926, 0.4696, 0.44006, 0.3953, 0.36583,
            1, 0.91245, 0.82516, 0.75509, 0.73002, 0.72981, 0.69322, 0.58531, 0.55107, 0.51104, 0.52494,
            1, 0.90093, 0.80544, 0.72608, 0.65636, 0.59168, 0.52708, 0.47371, 0.40552, 0.37283, 0.33035,
            1, 0.93931, 0.88567, 0.90422, 0.81683, 0.79991, 0.70447, 0.60059, 0.37515, 0.35733, 0.51773,
            1, 0.91965, 0.89799, 0.86972, 0.8631, 0.77861, 0.75065, 0.75243, 0.80435, 0.77969, 0.68337,
            1, 0.90101, 0.76215, 0.5141, 0.44212, 0.38238, 0.363, 0.3348, 0.36625, 0.39783, 0.42122,
        },
        } };
        w.k = k;
        // the level (snare_wires.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0924, 1.0851, 1.076, 1.0649, 1.0516, 1.0334, 1, 0.98663, 0.95783, 0.92603, 0.8901, 0.85145, 0.80728, 0.76481, 0.71689, 0.67206, 0.6434,
            1.0876, 1.0796, 1.07, 1.0585, 1.0453, 1.0281, 1, 0.95833, 0.90323, 0.85047, 0.80074, 0.75449, 0.7118, 0.67119, 0.63502, 0.6023, 0.57342,
            1.0853, 1.0774, 1.068, 1.0568, 1.0439, 1.0273, 1, 0.97422, 0.93531, 0.89482, 0.85334, 0.81291, 0.77321, 0.73417, 0.69737, 0.66291, 0.63252,
            1.0751, 1.0683, 1.0603, 1.0507, 1.0395, 1.0249, 1, 0.91442, 0.82838, 0.75054, 0.68121, 0.62117, 0.56832, 0.52146, 0.47987, 0.44361, 0.41228,
            1.0751, 1.0675, 1.0588, 1.0486, 1.037, 1.0224, 1, 0.88485, 0.77814, 0.68929, 0.6156, 0.55386, 0.50226, 0.45837, 0.42033, 0.38813, 0.36095,
            1.0859, 1.0778, 1.0681, 1.0567, 1.0436, 1.0266, 1, 0.83207, 0.69399, 0.58721, 0.50302, 0.43651, 0.38139, 0.33569, 0.29861, 0.26296, 0.24055,
            1.0955, 1.0867, 1.0762, 1.0639, 1.0495, 1.0309, 1, 0.80913, 0.6586, 0.5496, 0.46565, 0.40294, 0.35196, 0.31116, 0.27352, 0.24346, 0.22331,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.1085, 1.1001, 1.0896, 1.0768, 1.0613, 1.0402, 1, 0.92797, 0.82428, 0.72417, 0.63115, 0.55349, 0.48187, 0.42418, 0.37344, 0.33199, 0.30023,
            1.1076, 1.0962, 1.0833, 1.0686, 1.0524, 1.0321, 1, 1.0254, 1.0262, 1.0234, 1.0161, 1.0047, 0.99028, 0.9685, 0.94606, 0.90346, 0.8858,
            1.1117, 1.0999, 1.0863, 1.0707, 1.0533, 1.0319, 1, 1.0107, 1.0001, 0.98732, 0.96265, 0.93416, 0.90082, 0.8642, 0.82078, 0.7772, 0.73669,
            1.1144, 1.1018, 1.0872, 1.0706, 1.0523, 1.0302, 1, 1.0123, 1.003, 0.98657, 0.96722, 0.93985, 0.90801, 0.87161, 0.83389, 0.79379, 0.75495,
            1.1694, 1.1502, 1.1281, 1.1031, 1.0759, 1.0437, 1, 1.031, 1.0271, 1.0193, 0.99502, 0.97056, 0.93672, 0.89295, 0.84802, 0.8021, 0.753,
            1.138, 1.1227, 1.1051, 1.0848, 1.0624, 1.0355, 1, 1.0144, 1.0075, 0.99505, 0.97881, 0.96155, 0.94183, 0.91595, 0.88942, 0.85771, 0.82515,
            1.1103, 1.0986, 1.085, 1.0692, 1.0515, 1.0298, 1, 1.0079, 0.98821, 0.95931, 0.92242, 0.87962, 0.83708, 0.79064, 0.74455, 0.70075, 0.65839,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.1124, 1.1026, 1.0911, 1.0775, 1.0614, 1.0397, 1, 1.0518, 1.0737, 1.0748, 1.0698, 1.0976, 1.0982, 1.1387, 1.1427, 1.154, 1.1749,
            1.1279, 1.1144, 1.0988, 1.0808, 1.0605, 1.035, 1, 1.0877, 1.1139, 1.1279, 1.1339, 1.1458, 1.1625, 1.1765, 1.1852, 1.1967, 1.2064,
            1.0885, 1.079, 1.0681, 1.0554, 1.0411, 1.0232, 1, 1.0355, 1.0562, 1.0671, 1.0722, 1.0777, 1.0874, 1.1033, 1.1098, 1.1179, 1.1202,
            1.178, 1.1614, 1.1425, 1.1206, 1.0955, 1.0623, 1, 1.0604, 1.0914, 1.1148, 1.1437, 1.1759, 1.2116, 1.2467, 1.2882, 1.3215, 1.3569,
            1.112, 1.0995, 1.0852, 1.0688, 1.0507, 1.0286, 1, 1.0308, 1.0422, 1.0386, 1.0549, 1.0626, 1.0816, 1.0969, 1.1037, 1.1147, 1.1349,
            1.0872, 1.0777, 1.0669, 1.0545, 1.0405, 1.0231, 1, 1.0759, 1.0669, 1.0559, 1.0649, 1.0878, 1.0956, 1.0966, 1.0886, 1.0953, 1.1145,
            1.0978, 1.0875, 1.0757, 1.0619, 1.0464, 1.0268, 1, 1.0533, 1.0701, 1.0741, 1.0758, 1.0797, 1.0857, 1.0899, 1.0973, 1.1084, 1.1187,
        },
        } };
        w.lvl = lvl;
        return w;
    }();
    return c;
}
// The copper snare's Wire Tension in the Snare's way (Kris, 2026-12-23: the loose side as the Snare's variant K, the head all
// the way to the copper's wires-off model, "head A"; tools/fit/new_drums/copper_wires.py, the reference): the default
// kCopperWireDefault plays the wires-on model as fitted (no wire sustain stretch); tight side (0 .. the default) the copper's
// own range toward tight 1 (sweep B's t -> s table's tight half, 0 .. 0.237, squeezed into it); loose side the wires hitting
// the head (Drum::setWireContact), toward the wires-off model (the two share their slots).
constexpr double kCopperWireDefault = 0.15;
const Drum::WireContact& copperContact()
{
    static const Drum::WireContact c = [] {
        Drum::WireContact w;
        w.v0 = kCopperWireDefault;
        w.hnorm = 0.8397281879044546;   // copper_v3.py: the head's low tones' peak at full velocity
        w.headU = 1.0;    // the head all the way to the wires-off model (the wires' choke let go, Drum::setWireChoke)
        w.xdb = 0.0;      // V3: the rattle doesn't rise against the head
        w.split = true;   // V3: the wires' noise split at the head's range (1 .. 3 kHz)
        for (int i = 0; i < 7; ++i) w.vels.push_back(1 - i / 6.0);
        for (int i = 0; i <= 10; ++i) w.Ls.push_back(i / 10.0);
        // k (copper_v3.py table, V3): the rattle's energy over the tones' at the default's, per articulation
        const std::array<std::vector<double>, kNumArts> k { {
        // head: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.96854, 0.92225, 0.89185, 0.92418, 0.98243, 1.1181, 1.258, 1.3843, 1.3199, 1.1225,
            1, 0.96329, 0.91502, 0.8675, 0.86347, 0.92343, 0.9835, 1.119, 1.1814, 1.1749, 0.97651,
            1, 0.96214, 0.89505, 0.8765, 0.82371, 0.87447, 0.99582, 1.0607, 1.1445, 1.1279, 0.9815,
            1, 0.94672, 0.88175, 0.79787, 0.80442, 0.92115, 1.0288, 1.1436, 1.3601, 1.3225, 1.0305,
            1, 0.94999, 0.85984, 0.79414, 0.78951, 0.85229, 0.84043, 1.0454, 1.1972, 1.1105, 0.86065,
            1, 0.9449, 0.88054, 0.78604, 0.78261, 0.78038, 0.82422, 1.0481, 1.1659, 1.0205, 0.84547,
            1, 0.9855, 0.96514, 0.84405, 0.79937, 0.81356, 0.86677, 0.96619, 1.0502, 1.1453, 0.90829,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.98331, 0.96683, 0.96365, 1.0429, 1.069, 1.0686, 1.2332, 1.2807, 1.1537, 1.2136,
            1, 0.98446, 0.98748, 0.97838, 0.99821, 1.0665, 1.0918, 1.1657, 1.3189, 1.228, 1.1416,
            1, 0.98147, 0.95621, 0.9428, 0.96175, 1.0342, 1.0768, 1.1865, 1.2716, 1.2349, 1.1425,
            1, 0.98106, 0.92864, 0.95165, 0.94994, 1.0324, 1.0918, 1.1739, 1.2598, 1.192, 1.0792,
            1, 0.97576, 1.0077, 1.0246, 1.0766, 1.1307, 1.0599, 1.085, 1.2257, 1.247, 1.229,
            1, 0.98607, 0.9956, 1.0768, 1.1317, 1.1793, 1.2064, 1.1742, 1.2693, 1.2982, 1.2682,
            1, 0.99815, 1.0192, 1.0527, 1.1141, 1.178, 1.2702, 1.287, 1.3925, 1.3305, 1.4437,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.94755, 0.91815, 0.82703, 0.88911, 0.83822, 0.86425, 0.85807, 0.85889, 0.83488, 0.8186,
            1, 0.95623, 0.91473, 0.87067, 0.89626, 0.85844, 0.90292, 0.93046, 0.9352, 0.8712, 0.91409,
            1, 0.94793, 0.89423, 0.78254, 0.7964, 0.83369, 0.82722, 0.86584, 1.0383, 1.0165, 0.90656,
            1, 0.92061, 0.78343, 0.7042, 0.68804, 0.62059, 0.64222, 0.72931, 0.73881, 0.70204, 0.63283,
            1, 0.90739, 0.84235, 0.68529, 0.56116, 0.51111, 0.53777, 0.59187, 0.6622, 0.63136, 0.58198,
            1, 0.88235, 0.63548, 0.49609, 0.36011, 0.35773, 0.30259, 0.32131, 0.42374, 0.44214, 0.46221,
            1, 0.94206, 0.86594, 0.7113, 0.49073, 0.35906, 0.28328, 0.26805, 0.33635, 0.43103, 0.80767,
        },
        } };
        w.k = k;
        // the level (copper_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0613, 1.0538, 1.0455, 1.0364, 1.0266, 1.0155, 1, 0.99066, 0.98301, 0.97384, 0.96538, 0.95377, 0.9395, 0.9276, 0.91684, 0.91606, 0.91941,
            1.061, 1.0534, 1.045, 1.0359, 1.0261, 1.0151, 1, 0.99351, 0.98478, 0.97589, 0.96671, 0.95507, 0.94377, 0.92878, 0.91822, 0.91349, 0.91699,
            1.0684, 1.0597, 1.0501, 1.0398, 1.0288, 1.0166, 1, 0.99661, 0.98872, 0.97847, 0.97078, 0.95794, 0.942, 0.92941, 0.91614, 0.91087, 0.91398,
            1.085, 1.0729, 1.0599, 1.0465, 1.0326, 1.0182, 1, 1.0059, 0.99612, 0.99415, 0.98718, 0.96734, 0.95114, 0.93002, 0.90643, 0.91027, 0.92998,
            1.1097, 1.0926, 1.0749, 1.0569, 1.0389, 1.0208, 1, 1.0136, 1.0176, 1.0166, 1.0055, 0.98551, 0.97522, 0.92964, 0.89534, 0.90711, 0.94121,
            1.1223, 1.1038, 1.0846, 1.0648, 1.0448, 1.0242, 1, 1.0223, 1.0264, 1.0352, 1.0273, 1.0219, 1.0024, 0.94141, 0.91127, 0.94072, 0.97228,
            1.154, 1.1329, 1.1104, 1.0864, 1.0612, 1.0341, 1, 1.0279, 1.0231, 1.0467, 1.0536, 1.0472, 1.025, 0.99737, 0.97391, 0.95572, 1.0178,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0746, 1.0645, 1.0533, 1.0412, 1.028, 1.0138, 1, 1.0103, 1.0086, 1.0074, 1.0018, 0.9997, 0.99741, 0.98591, 0.98072, 0.98643, 0.98041,
            1.0682, 1.0591, 1.0491, 1.0381, 1.0262, 1.0133, 1, 1.0049, 1.0012, 1.001, 0.99934, 0.99414, 0.99086, 0.98488, 0.97258, 0.97495, 0.97501,
            1.0621, 1.0541, 1.0452, 1.0355, 1.0249, 1.0128, 1, 1.0018, 0.99967, 0.9971, 0.99491, 0.98936, 0.98417, 0.97596, 0.96762, 0.96575, 0.96504,
            1.051, 1.0445, 1.0373, 1.0293, 1.0205, 1.0105, 1, 1.0008, 1.0001, 0.99763, 0.99593, 0.98986, 0.98443, 0.97833, 0.97191, 0.96991, 0.96855,
            1.0477, 1.0416, 1.0348, 1.0273, 1.0191, 1.0101, 1, 1.0034, 1.0008, 0.99917, 0.99609, 0.99218, 0.9917, 0.98897, 0.98252, 0.9788, 0.97679,
            1.0485, 1.0421, 1.0351, 1.0275, 1.0193, 1.0096, 1, 1.0042, 1.0025, 0.99832, 0.9955, 0.99231, 0.99007, 0.99059, 0.98631, 0.98323, 0.9833,
            1.0514, 1.0446, 1.0367, 1.0285, 1.0196, 1.01, 1, 1.004, 1.0015, 0.99926, 0.99618, 0.99292, 0.9882, 0.98829, 0.98315, 0.98539, 0.97942,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0559, 1.0465, 1.0367, 1.027, 1.0175, 1.0085, 1, 1.0349, 1.0253, 1.0296, 1.0124, 1.015, 0.99802, 0.99418, 0.99219, 0.99061, 0.98763,
            1.0583, 1.0481, 1.0376, 1.0273, 1.0173, 1.0081, 1, 1.0392, 1.0348, 1.0303, 1.0191, 1.0172, 0.99993, 0.99852, 0.9757, 0.98522, 0.97866,
            1.0586, 1.0479, 1.0371, 1.0264, 1.0163, 1.0071, 1, 1.0395, 1.0378, 1.0437, 1.0381, 1.0249, 1.0168, 1.0008, 0.9724, 0.95709, 0.97732,
            1.0608, 1.0498, 1.0386, 1.0276, 1.017, 1.0074, 1, 1.0581, 1.0785, 1.0819, 1.0698, 1.0755, 1.0668, 1.0488, 1.0321, 1.0447, 1.0452,
            1.0701, 1.0576, 1.0448, 1.0322, 1.0201, 1.0089, 1, 1.0708, 1.0756, 1.1036, 1.1223, 1.1249, 1.1129, 1.094, 1.0778, 1.0789, 1.0871,
            1.0719, 1.0588, 1.0455, 1.0325, 1.0202, 1.0089, 1, 1.0656, 1.1141, 1.1304, 1.1458, 1.1486, 1.1466, 1.1407, 1.1169, 1.113, 1.115,
            1.0661, 1.054, 1.0418, 1.0297, 1.0184, 1.0081, 1, 1.0436, 1.0425, 1.0348, 1.044, 1.0758, 1.1015, 1.1097, 1.0912, 1.0986, 1.0841,
        },
        } };
        w.lvl = lvl;
        return w;
    }();
    return c;
}
// The piccolo's and the Popcorn Snare's Wire Tension in the Snare's way (Kris, 2026-12-23; tools/fit/new_drums/sp_wires.py, the
// reference): the default kSpWireDefault plays the wires-on model as fitted (no wire sustain stretch); tight side (0 .. the
// default) the Snare's range toward a little tighter (its t -> s steps, its anchors); loose side the wires hitting the head
// (Drum::setWireContact) toward the wires-off model (derived from the wires-on one, the same slots), the head halfway to it.
// V3 (Kris, 2026-12-23; tools/fit/new_drums/sp_v3.py): as the Snare's, the head all the way to it, the wires' noise split at
// 1 .. 3 kHz, the rattle at the default's balance, each hit's level held at the default's (their contact tables).
constexpr double kSpWireDefault = 0.15;
const Drum::WireContact& piccoloContact()
{
    static const Drum::WireContact c = [] {
        Drum::WireContact w;
        w.v0 = kSpWireDefault;
        w.hnorm = 0.5138456694063376;   // sp_v3.py: the head's low tones' peak at full velocity
        w.headU = 1.0;    // V3: the head all the way to its wires-off model
        w.xdb = 0.0;      // V3: the rattle doesn't rise against the head
        w.split = true;   // V3: the wires' noise split at the head's range (1 .. 3 kHz)
        for (int i = 0; i < 7; ++i) w.vels.push_back(1 - i / 6.0);
        for (int i = 0; i <= 10; ++i) w.Ls.push_back(i / 10.0);
        // k (sp_v3.py table, V3): the rattle's energy over the tones' at the default's, per articulation
        const std::array<std::vector<double>, kNumArts> k { {
        // head: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0702, 1.2478, 1.4872, 1.814, 2.1229, 2.3899, 2.4888, 2.7562, 3.1413, 3.48,
            1, 1.0673, 1.1731, 1.3071, 1.6666, 1.9684, 2.0599, 1.9589, 1.9785, 2.0904, 2.3068,
            1, 1.0535, 1.139, 1.2652, 1.4671, 1.8535, 1.8873, 1.9385, 2.1243, 2.0561, 2.0964,
            1, 1.0328, 1.0893, 1.2463, 1.5471, 1.7368, 1.8144, 2.079, 2.075, 2.1671, 2.3416,
            1, 1.0472, 1.0851, 1.2432, 1.4752, 1.6588, 1.7979, 2.0288, 2.0182, 2.1939, 2.251,
            1, 1.0042, 1.0518, 1.0545, 1.2692, 1.5351, 1.8115, 1.9764, 1.974, 1.8734, 2.0774,
            1, 1.0031, 1.0112, 1.0586, 1.069, 1.3441, 1.487, 1.634, 1.5695, 1.4828, 1.3361,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0129, 1.0157, 1.1394, 1.2391, 1.323, 1.4254, 1.5016, 1.5993, 1.6176, 1.9237,
            1, 1.0281, 1.0705, 1.189, 1.3719, 1.5129, 1.5438, 1.6506, 1.6482, 1.7367, 1.891,
            1, 1.0057, 1.0157, 1.0599, 1.1984, 1.3402, 1.3783, 1.4712, 1.4914, 1.6229, 1.7586,
            1, 1.0334, 1.1274, 1.2406, 1.3611, 1.4905, 1.6591, 1.5465, 1.7602, 1.7068, 2.0019,
            1, 0.97318, 0.98518, 1.0269, 1.0422, 1.113, 1.1527, 1.2135, 1.2847, 1.3736, 1.4226,
            1, 1.006, 1.0506, 1.1332, 1.1748, 1.2525, 1.2951, 1.3527, 1.5052, 1.5453, 1.6867,
            1, 1.0115, 1.0458, 1.0847, 1.1243, 1.1819, 1.2395, 1.2778, 1.4261, 1.4758, 1.723,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.96077, 0.91814, 0.88819, 0.8611, 0.8433, 0.79254, 0.74463, 0.71101, 0.65551, 0.62691,
            1, 0.94313, 0.90117, 0.86306, 0.84159, 0.80428, 0.81965, 0.78795, 0.72574, 0.72208, 0.68795,
            1, 0.9155, 0.82911, 0.7994, 0.71502, 0.64901, 0.6698, 0.68409, 0.65112, 0.60945, 0.54609,
            1, 0.93097, 0.89056, 0.85073, 0.80502, 0.80141, 0.83091, 0.76983, 0.75101, 0.67984, 0.70951,
            1, 0.93702, 0.93651, 0.8826, 0.90892, 0.82232, 0.80127, 0.81384, 0.75501, 0.66691, 0.6977,
            1, 0.93185, 0.87348, 0.82128, 0.7934, 0.72163, 0.64502, 0.63731, 0.64747, 0.59653, 0.49503,
            1, 0.94446, 0.89754, 0.92425, 0.78165, 0.82206, 0.75747, 0.70828, 0.71718, 0.68675, 0.66941,
        },
        } };
        w.k = k;
        // the level (sp_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0541, 1.0499, 1.0447, 1.0385, 1.031, 1.0206, 1, 0.97578, 0.93017, 0.88011, 0.82497, 0.77077, 0.71822, 0.67504, 0.62543, 0.57475, 0.53028,
            1.0524, 1.0481, 1.0431, 1.037, 1.0299, 1.0201, 1, 0.98611, 0.95121, 0.91467, 0.86308, 0.81428, 0.78155, 0.74326, 0.712, 0.6759, 0.63265,
            1.0485, 1.0452, 1.041, 1.0358, 1.0294, 1.0201, 1, 0.97801, 0.94495, 0.91062, 0.87345, 0.8265, 0.79797, 0.76731, 0.72981, 0.70231, 0.67138,
            1.049, 1.0452, 1.0406, 1.035, 1.0282, 1.0188, 1, 0.97914, 0.94663, 0.90907, 0.86073, 0.8113, 0.77793, 0.73275, 0.70111, 0.66445, 0.62397,
            1.0549, 1.0507, 1.0456, 1.0394, 1.032, 1.0217, 1, 0.97481, 0.94178, 0.9035, 0.86073, 0.81984, 0.77234, 0.72859, 0.69992, 0.65962, 0.62612,
            1.0643, 1.0587, 1.0522, 1.0447, 1.0361, 1.0244, 1, 1.0021, 0.97701, 0.95595, 0.91287, 0.87169, 0.81703, 0.78283, 0.76199, 0.74564, 0.69115,
            1.0726, 1.0672, 1.0606, 1.0525, 1.0427, 1.0289, 1, 0.9714, 0.93461, 0.89642, 0.86008, 0.80184, 0.75842, 0.71525, 0.68612, 0.66206, 0.62965,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0369, 1.0336, 1.0296, 1.0248, 1.019, 1.0112, 1, 0.99586, 0.98174, 0.95964, 0.9361, 0.91302, 0.88751, 0.86167, 0.83676, 0.81398, 0.78184,
            1.037, 1.0336, 1.0296, 1.0248, 1.0191, 1.0109, 1, 1.0082, 0.99732, 0.98095, 0.96357, 0.94407, 0.92638, 0.90423, 0.8851, 0.86415, 0.8396,
            1.0386, 1.0349, 1.0305, 1.0253, 1.0191, 1.0111, 1, 1.0132, 1.0067, 0.99257, 0.97411, 0.95265, 0.92854, 0.90527, 0.87936, 0.85113, 0.82299,
            1.026, 1.0236, 1.0207, 1.0177, 1.0137, 1.0086, 1, 1.0096, 1.0034, 0.9962, 0.98582, 0.97537, 0.96069, 0.95632, 0.9344, 0.92691, 0.90638,
            1.0209, 1.0192, 1.0171, 1.0145, 1.0113, 1.0071, 1, 1.0102, 1.0123, 1.011, 1.0079, 1.0016, 0.99409, 0.98384, 0.97118, 0.95564, 0.9383,
            1.0337, 1.0312, 1.0281, 1.0242, 1.0185, 1.0119, 1, 1.0028, 0.99625, 0.98684, 0.97736, 0.96528, 0.95261, 0.93723, 0.91934, 0.90127, 0.87985,
            1.0395, 1.0367, 1.033, 1.0284, 1.0228, 1.0148, 1, 0.99093, 0.97247, 0.94972, 0.92315, 0.89342, 0.86027, 0.82752, 0.79447, 0.76155, 0.72727,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.011, 1.0098, 1.0084, 1.0067, 1.0048, 1.0025, 1, 1.0071, 1.005, 1.0017, 1.0007, 0.99986, 1.0004, 0.99863, 0.99826, 0.99873, 0.99786,
            1.0157, 1.0139, 1.0119, 1.0095, 1.0068, 1.0035, 1, 1.006, 1.0048, 1.0037, 0.99982, 0.99938, 0.99777, 0.99809, 0.99937, 0.9975, 0.99649,
            1.0201, 1.0178, 1.0152, 1.0121, 1.0087, 1.0045, 1, 1.0117, 1.0156, 1.0121, 1.0134, 1.0146, 1.012, 1.0077, 1.008, 1.008, 1.0075,
            1.0188, 1.0167, 1.0142, 1.0113, 1.0081, 1.0042, 1, 1.0174, 1.0181, 1.0162, 1.0141, 1.0119, 1.0088, 1.0102, 1.0095, 1.0098, 1.007,
            1.0106, 1.0094, 1.0081, 1.0065, 1.0046, 1.0024, 1, 1.0116, 1.0101, 1.0087, 1.006, 1.0073, 1.0071, 1.0063, 1.0056, 1.006, 1.0044,
            1.0216, 1.0191, 1.0163, 1.0131, 1.0094, 1.0048, 1, 1.0197, 1.0182, 1.014, 1.0119, 1.0136, 1.0149, 1.015, 1.0124, 1.0121, 1.0155,
            1.0219, 1.0194, 1.0166, 1.0133, 1.0095, 1.0049, 1, 1.012, 1.008, 0.99296, 1.0025, 0.99348, 0.99721, 0.9996, 0.99677, 0.99928, 1.0021,
        },
        } };
        w.lvl = lvl;
        return w;
    }();
    return c;
}
const Drum::WireContact& popcornContact()
{
    static const Drum::WireContact c = [] {
        Drum::WireContact w;
        w.v0 = kSpWireDefault;
        w.hnorm = 0.6635249674941177;   // sp_v3.py: the head's low tones' peak at full velocity
        w.headU = 1.0;    // V3: the head all the way to its wires-off model
        w.xdb = 0.0;      // V3: the rattle doesn't rise against the head
        w.split = true;   // V3: the wires' noise split at the head's range (1 .. 3 kHz)
        for (int i = 0; i < 7; ++i) w.vels.push_back(1 - i / 6.0);
        for (int i = 0; i <= 10; ++i) w.Ls.push_back(i / 10.0);
        // k (sp_v3.py table, V3): the rattle's energy over the tones' at the default's, per articulation
        const std::array<std::vector<double>, kNumArts> k { {
        // head: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0663, 1.2009, 1.3884, 1.6211, 1.7713, 1.7881, 1.7546, 1.9467, 2.0127, 2.3421,
            1, 1.1045, 1.273, 1.5228, 1.6677, 2.0102, 1.9378, 1.8626, 2.1377, 2.2892, 2.6003,
            1, 1.0629, 1.1905, 1.3358, 1.5288, 1.6882, 1.6953, 1.5625, 1.723, 1.7216, 2.0433,
            1, 1.0854, 1.2438, 1.4158, 1.6819, 1.9963, 2.0506, 2.31, 2.3914, 2.4426, 2.8176,
            1, 1.0401, 1.1295, 1.2825, 1.367, 1.5199, 1.6338, 1.4712, 1.496, 1.6475, 1.7926,
            1, 1.0246, 1.0604, 1.0507, 1.2853, 1.4679, 1.769, 1.9184, 1.9729, 2.2353, 2.5954,
            1, 0.95326, 0.91976, 0.947, 0.85436, 0.76585, 0.77552, 0.90818, 1.0188, 0.98662, 1.1433,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0068, 1.0022, 1.0202, 1.082, 1.1133, 1.0701, 1.0352, 1.0589, 1.0945, 1.0751,
            1, 0.95314, 0.94079, 0.93871, 0.87717, 0.91089, 0.88464, 0.8325, 0.79847, 0.81488, 0.81279,
            1, 1.0097, 1.1012, 1.1861, 1.2094, 1.4317, 1.3403, 1.2545, 1.3083, 1.3998, 1.4345,
            1, 0.99288, 1.0718, 1.1377, 1.2676, 1.2266, 1.4059, 1.2235, 1.1148, 1.258, 1.2542,
            1, 1.0054, 1.0145, 1.065, 1.1106, 1.1526, 1.1507, 1.2246, 1.1985, 1.2595, 1.3145,
            1, 1.0024, 1.0176, 1.0684, 1.1014, 1.1381, 1.2236, 1.3572, 1.334, 1.3717, 1.6579,
            1, 1.0217, 1.0461, 1.0711, 1.1485, 1.2535, 1.4055, 1.5065, 1.6758, 1.6104, 1.7764,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.95108, 0.92222, 0.87897, 0.90967, 0.80564, 0.82164, 0.78027, 0.70911, 0.71963, 0.63973,
            1, 0.94629, 0.87723, 0.88685, 0.88233, 0.80298, 0.8478, 0.79452, 0.74216, 0.77773, 0.68359,
            1, 0.93088, 0.89012, 0.83258, 0.79442, 0.71761, 0.8057, 0.75966, 0.72411, 0.76311, 0.60557,
            1, 0.92515, 0.88624, 0.83428, 0.79649, 0.83209, 0.77453, 0.79117, 0.66774, 0.68318, 0.68968,
            1, 0.93746, 0.90368, 0.85456, 0.82919, 0.83301, 0.85035, 0.84405, 0.86846, 0.7619, 0.72555,
            1, 0.91405, 0.85578, 0.8054, 0.78008, 0.72448, 0.64426, 0.63716, 0.66006, 0.67274, 0.53367,
            1, 0.95162, 0.90856, 0.92464, 0.93459, 0.84355, 0.75115, 0.75404, 0.78128, 0.74571, 0.77506,
        },
        } };
        w.k = k;
        // the level (sp_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0434, 1.0413, 1.0384, 1.0345, 1.0291, 1.0206, 1, 0.96559, 0.92374, 0.87898, 0.83155, 0.78618, 0.74402, 0.70181, 0.65387, 0.60942, 0.56207,
            1.0442, 1.0411, 1.0373, 1.0326, 1.0268, 1.0186, 1, 0.96316, 0.91979, 0.87357, 0.83348, 0.78339, 0.75058, 0.71672, 0.66809, 0.62335, 0.5763,
            1.0471, 1.0435, 1.039, 1.0337, 1.0273, 1.0184, 1, 0.97456, 0.93852, 0.90163, 0.86385, 0.82645, 0.79645, 0.77082, 0.7324, 0.7013, 0.65791,
            1.0485, 1.045, 1.0406, 1.0353, 1.0287, 1.0195, 1, 0.97334, 0.93601, 0.89723, 0.85303, 0.80543, 0.76867, 0.72243, 0.68185, 0.64379, 0.59888,
            1.0658, 1.0589, 1.0513, 1.0427, 1.0334, 1.0216, 1, 0.98192, 0.94601, 0.90549, 0.87488, 0.83713, 0.79849, 0.77672, 0.74889, 0.70948, 0.67106,
            1.0605, 1.0548, 1.0482, 1.0408, 1.0325, 1.0216, 1, 0.97187, 0.9423, 0.91944, 0.87107, 0.82478, 0.77531, 0.74024, 0.70977, 0.6649, 0.6155,
            1.0675, 1.0608, 1.0533, 1.0447, 1.0351, 1.0226, 1, 1.0015, 0.98878, 0.96734, 0.95765, 0.94559, 0.91562, 0.87358, 0.82735, 0.80069, 0.75658,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0429, 1.0394, 1.0348, 1.0292, 1.0224, 1.0132, 1, 0.99231, 0.98427, 0.97379, 0.96061, 0.94711, 0.93642, 0.92323, 0.9088, 0.89265, 0.88009,
            1.0423, 1.0386, 1.0339, 1.0282, 1.0213, 1.012, 1, 1.0029, 0.99589, 0.98638, 0.97637, 0.96292, 0.95038, 0.93749, 0.92339, 0.90816, 0.89264,
            1.0448, 1.041, 1.0364, 1.0305, 1.0235, 1.0139, 1, 1.0029, 0.99581, 0.98707, 0.97688, 0.96177, 0.95074, 0.93764, 0.92003, 0.89913, 0.87706,
            1.0356, 1.0326, 1.0289, 1.0243, 1.0189, 1.0116, 1, 1.0078, 1.0026, 0.99796, 0.9916, 0.98874, 0.98135, 0.98156, 0.98047, 0.97433, 0.96914,
            1.0443, 1.0407, 1.0361, 1.03, 1.0232, 1.0141, 1, 1.0122, 1.0094, 1.0058, 1.0017, 1.0002, 1.0007, 1.0003, 1.0026, 1.004, 1.0021,
            1.073, 1.0675, 1.0605, 1.0515, 1.0404, 1.025, 1, 1.0151, 1.0117, 1.0014, 0.99354, 0.98135, 0.97012, 0.95679, 0.94466, 0.93155, 0.91736,
            1.1097, 1.1025, 1.0924, 1.079, 1.0617, 1.0376, 1, 0.97374, 0.9406, 0.90346, 0.86314, 0.82216, 0.78238, 0.74471, 0.70868, 0.67562, 0.64396,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0111, 1.0099, 1.0085, 1.0068, 1.0049, 1.0025, 1, 1.0101, 1.0073, 1.0051, 1.0003, 1.0012, 1.0001, 0.99993, 1.0006, 0.99846, 0.99922,
            1.0156, 1.0139, 1.0119, 1.0095, 1.0068, 1.0035, 1, 1.0073, 1.0088, 1.0036, 1.0014, 1.0017, 0.99705, 0.99906, 0.99979, 0.99625, 0.99831,
            1.0198, 1.0176, 1.015, 1.012, 1.0086, 1.0044, 1, 1.0121, 1.0136, 1.0136, 1.0117, 1.0135, 1.0075, 1.0083, 1.0081, 1.0044, 1.0075,
            1.0197, 1.0175, 1.0149, 1.0119, 1.0085, 1.0044, 1, 1.0184, 1.0194, 1.0167, 1.0149, 1.0115, 1.0125, 1.0099, 1.0112, 1.0087, 1.0062,
            1.0118, 1.0105, 1.0089, 1.0071, 1.0051, 1.0026, 1, 1.0126, 1.0123, 1.0098, 1.0088, 1.0078, 1.0067, 1.0058, 1.0043, 1.0049, 1.0039,
            1.0193, 1.0171, 1.0146, 1.0117, 1.0083, 1.0043, 1, 1.0221, 1.0214, 1.0167, 1.0145, 1.0148, 1.0175, 1.0155, 1.0137, 1.012, 1.0154,
            1.0197, 1.0174, 1.0149, 1.0119, 1.0085, 1.0044, 1, 1.0118, 1.0076, 0.99585, 0.98789, 0.99265, 1.0012, 0.99822, 0.99525, 0.99102, 0.9897,
        },
        } };
        w.lvl = lvl;
        return w;
    }();
    return c;
}
double lugShare(const char* key)
{
    const juce::String k(key);
    if (k.startsWith("kick")) return 0.0;
    if (k.startsWith("octo") || k.startsWith("gong")) return 0.5;
    return 1.0;
}
juce::String percentText(float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; }


// A MIDI map's format tag and version (docs/PLUGIN.md, "MIDI maps"): 2 since the kit cymbals are in it.
constexpr const char* kMapFormat = "Modalis MIDI map";
constexpr int kMapVersion = 2;

// The notes a map keeps for a kit cymbal, under Cymbalis's session keys and as Cymbalis saves them
// (cymbalis::session::toAttributes): every row of the cymbals' shared note set (note_BELL ..
// note_RIM, preset 0's), then each preset with notes of its own (the hi-hat: note_hihat_BELL ..
// note_hihat_BOW2), the rows it has. f(preset, row, key).
template <typename F>
void forEachMapNote(F&& f)
{
    for (int r = 0; r < kCymbalRows; ++r) f(0, r, juce::String(cymbalis::session::noteKey(0, r)));
    for (int p = 0; p < cymbalis::kNumPresets; ++p)
        if (cymbalis::kPresets[(size_t) p].ownNotes)
            for (int r = 0; r < kCymbalRows; ++r)
                if (cymbalis::rowPlays(p, r)) f(p, r, juce::String(cymbalis::session::noteKey(p, r)));
}

juce::var noteVar(int note) { return note < 0 ? juce::var() : juce::var(note); }

// The map's "cymbals" part: per kit cymbal (by its key) its channel, pedal CC and notes.
template <typename Channel, typename PedalCc, typename Note>
juce::var cymbalsMapVar(Channel&& channel, PedalCc&& pedalCc, Note&& note)
{
    auto* all = new juce::DynamicObject();
    for (int k = 0; k < kNumKitCymbals; ++k)
    {
        auto* c = new juce::DynamicObject();
        c->setProperty("channel", channel(k));
        c->setProperty("pedal_cc", pedalCc(k));
        auto* notes = new juce::DynamicObject();
        forEachMapNote([&](int p, int r, const juce::String& key) { notes->setProperty(key, noteVar(note(k, p, r))); });
        c->setProperty("notes", juce::var(notes));
        all->setProperty(kKitCymbals[(size_t) k].key, juce::var(c));
    }
    return juce::var(all);
}

juce::String dbText(float v, int)
{
    return v <= TympanisProcessor::kLevelMinDb + 1e-3f ? juce::String("-inf") : juce::String(v, 1);
}
double dbGain(float v) { return v <= TympanisProcessor::kLevelMinDb + 1e-3f ? 0.0 : std::pow(10.0, v / 20.0); }

juce::NormalisableRange<float> levelRange()
{
    juce::NormalisableRange<float> r(TympanisProcessor::kLevelMinDb, TympanisProcessor::kLevelMaxDb, 0.1f);
    r.setSkewForCentre(-12.0f);
    return r;
}

// The baked kit is embedded packed (resources/bake/*.bake.json -> tools/pack_bake -> BinaryData;
// plugin/PackedBake.h): it unpacks to the bake's JSON tree, bit for bit.
json::Value bakeTree(const juce::String& key)
{
    const juce::String file = key + ".bake.json";
    const juce::String res = packed::resourceName(file).replaceCharacter('.', '_');
    int size = 0;
    const char* data = BinaryData::getNamedResource(res.toRawUTF8(), size);
    if (data == nullptr) throw std::runtime_error(("missing resource " + res).toStdString());
    return packed::unpack(data, (size_t) size, file.toStdString());
}

// A cymbal preset's packed bake (Cymbalis's packer, CMakeLists.txt), compiled in beside the drums'
// bakes, found by its file name (nova_ride.bake.pack) as Cymbalis's findResource finds it: the
// preset library's lookup.
const void* findCymbalPack(const std::string& packName, std::size_t& size)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (packName == BinaryData::originalFilenames[i])
        {
            int n = 0;
            const char* data = BinaryData::getNamedResource(BinaryData::namedResourceList[i], n);
            size = data != nullptr ? (std::size_t) n : 0;
            return data;
        }
    size = 0;
    return nullptr;
}

} // namespace

// Builds the kit cymbals' next cymbals and frees retired ones (each instrument's loaderTick), off
// the audio thread, every 10 ms, as Cymbalis's loader thread does. It polls: the audio thread only
// stores atomics and never wakes it.
class TympanisProcessor::CymbalLoader final : public juce::Thread
{
public:
    explicit CymbalLoader(TympanisProcessor& p) : juce::Thread("Modalis cymbal loader"), owner(p) {}
    void run() override
    {
        while (! threadShouldExit())
        {
            for (auto& c : owner.cymbals) c.instrument->loaderTick();
            wait(10);
        }
    }

private:
    TympanisProcessor& owner;
};

// Each drum's settings (DrumSettings.h; Kris, 2026-12-10: no longer host parameters), with the ranges,
// defaults and texts they had as host parameters, under the same ids.
void TympanisProcessor::makeSlotSettings(size_t d)
{
    using A = juce::AudioParameterFloatAttributes;
    {
        const juce::String name(slots[d].name);
        // Snares On/Off (Kris, 2026-11-26): which of the drum's two models a new hit plays, wires
        // on (default) or off; the Snare and the Popcorn Snare only
        if (slots[d].engineOff >= 0)
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "snares"), 1 }, name + " Snares", true,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool on, int) { return juce::String(on ? "On" : "Off"); })));
        // Snare Wood Hoops (Kris, 2026-11-28, mockups 75-78, render 79 D): die-cast (default) or
        // maple wood hoops; the Snare only (the piccolo has die-cast hoops). Wood: its
        // cross stick strikes the wood (Drum::setWoodHoops)
        if (typeKey(slots[d]) == "snare1")
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "hoops"), 1 }, name + " Wood Hoops", false,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool on, int) { return juce::String(on ? "Wood" : "Die-cast"); })));
        // Tom Wood Hoops (Kris, 2026-12-05): die-cast (default) or purpleheart wood hoops on the rack
        // and floor toms; wood: their rim shots strike the wood (Drum::setWoodHoops, kWoodTonePurple)
        if (hasTomWoodHoops(slots[d]))
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "hoops"), 1 }, name + " Wood Hoops", false,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool on, int) { return juce::String(on ? "Purpleheart" : "Die-cast"); })));
        // Snare Wire Tension (Kris, 2026-11-26): 0 tight .. 1 loose; the wires-on model only. The Snare (Kris, 2026-12-22), the
        // copper snare, the piccolo and the Popcorn Snare (2026-12-23): their default (kSnareWireDefault, kCopperWireDefault,
        // kSpWireDefault: the model as fitted), a short travel tighter
        if (slots[d].engineOff >= 0)
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "wire_tension"), 1 }, name + " Snare Wire Tension",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), typeKey(slots[d]) == "snare1" ? (float) kSnareWireDefault
                                                                     : typeKey(slots[d]) == "snarecu" ? (float) kCopperWireDefault
                                                                     : (typeKey(slots[d]) == "snarepic" || typeKey(slots[d]) == "snare4") ? (float) kSpWireDefault : 0.0f));
        // Tune: -4 .. +4 semitones; the roto-toms an octave, -6 .. +6 (Kris, 2026-12-11)
        const float tr = tuneRangeSt(slots[d]);
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "tune"), 1 }, name + " Tune",
            juce::NormalisableRange<float>(-tr, tr, 0.01f), 0.0f, A().withLabel("st")));
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "lug_detune"), 1 }, name + " Lug Detune",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));
        juce::NormalisableRange<float> decay(0.25f, 4.0f, 0.01f);
        decay.setSkewForCentre(1.0f);
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "decay"), 1 }, name + " Decay",
            decay, 1.0f, A().withLabel("x")));
        if (slots[d].strikePos)
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "strike_pos"), 1 }, name + " Strike Position",
                juce::NormalisableRange<float>(0.0f, 0.95f, 0.005f), 0.35f));
        else
            // the bass drums: Beater Height (Kris, 2026-11-29), the beater lowered 0 .. 2" from
            // where it is (the default); it lands straight above the head's centre
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "beater_height"), 1 }, name + " Beater Height",
                juce::NormalisableRange<float>(-2.0f, 0.0f, 0.25f), 0.0f, A().withLabel("in")));
        // Hit Variation (Kris, 2026-11-29): how far each hit lands from where it is aimed; not on
        // the bass drums (their beater lands in one place). 0.25: as before
        if (slots[d].strikePos)
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "hit_variation"), 1 }, name + " Hit Variation",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.25f,
                A().withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; })));
        // Size: the shell's depth (Kris, 2026-11-25), -4 .. +2" in 1" steps (the floor toms -6 .. 0,
        // Kris 2026-11-28); it plays on Toms 1-4 and the floor toms
        // only (on the other drums it stays, greyed out in the editor, and changes nothing)
        // The snares don't resize (Kris, 2026-12-13: the piccolo a drum of its own; until then the Snare's Size
        // was a STANDARD / PICCOLO switch): theirs stays, hidden in the editor, and changes nothing
        const float dp = (float) slots[d].depthIn;
        // the bass drums' Size: the head's diameter, 22" (the default, as recorded) or 18" (Kris, 2026-12-06)
        if (! slots[d].strikePos)
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "size"), 1 }, name + " Size", false,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool small, int) { return juce::String(small ? "18\"" : "22\""); })));
        else
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "size"), 1 }, name + " Size",
                juce::NormalisableRange<float>(dp - (float) depthDownIn(slots[d]), dp + (float) depthUpIn(slots[d]), 1.0f), dp, A().withLabel("in")));
        // Shell Resonance (Kris, 2026-11-28; mockup 69): the maple shell ringing in its own modes,
        // 0 off (the default: exactly as before) .. 1 full; 0.5 as heard in render 68
        // (Kit::setShellResonance, Shell.h)
        // (not on the roto-toms: no shell, Kris 2026-12-11)
        if (hasShell(slots[d]))
            drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "shell"), 1 }, name + " Shell Resonance",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "level"), 1 }, name + " Level",
            levelRange(), 0.0f, A().withLabel("dB").withStringFromValueFunction(dbText)));
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "pan"), 1 }, name + " Pan",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), defaultPan(std::string(typeKey(slots[d])).c_str())));
        // (Rim Shots by Velocity, a switch here from 2026-11-29, is the velocity map's rim-shot
        // threshold since 2026-12-06: Kris, the switch removed; a session with it on opens at 120)
        drumSettings.add(std::make_unique<SettingFloat>(juce::ParameterID { pid(d, "vel_sens"), 1 }, name + " Velocity Sensitivity",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 1.0f,
            A().withStringFromValueFunction(percentText)
               .withValueFromStringFunction([](const juce::String& s) { return s.retainCharacters("0123456789.-").getFloatValue() / 100.0f; })));
        // Heads (Kris, 2026-12-05): STANDARD, as recorded (the default) or CALFTONE, a calf-style
        // synthetic head (Drum::setCalf); the snares, toms and bass drums (not the gong drum, octobans)
        if (hasHeadChoice(slots[d]))
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "heads"), 1 }, name + " Heads", false,
            juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool calf, int) { return juce::String(calf ? "Calftone" : "Standard"); })));
        // Beater (Kris, 2026-12-05): PLASTIC, as recorded (the default) or FELT, a soft fleece
        // beater (Drum::setFeltBeater); the bass drums
        if (! slots[d].strikePos)
            drumSettings.add(std::make_unique<SettingBool>(juce::ParameterID { pid(d, "beater"), 1 }, name + " Beater", false,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([](bool felt, int) { return juce::String(felt ? "Felt" : "Plastic"); })));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout TympanisProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<P>(juce::ParameterID { "snare_buzz", 1 }, "Snare Buzz",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f));
    layout.add(std::make_unique<P>(juce::ParameterID { "main_volume", 1 }, "Main Volume",
        levelRange(), 0.0f, A().withLabel("dB").withStringFromValueFunction(dbText)));
    return layout;
}

TympanisProcessor::TympanisProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      params(*this, nullptr, "TympanisParams", createLayout())
{
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        setVelocityMap((int) d, VelocityMap {});
    buzzParam = params.getRawParameterValue("snare_buzz");
    mainParam = params.getRawParameterValue("main_volume");
    for (auto& c : drumChannels) c.store(kDefaultMidiChannel);
    mapBase = generalMidiJson();

    try
    {
        kitData = std::make_unique<KitData>();
        std::vector<std::string> keys;
        parseKitHeader(bakeTree("kit"), *kitData, keys);
        if (keys.size() != kEngineDrums.size()) throw std::runtime_error("baked kit has the wrong number of drums");
        for (size_t e = 0; e < kEngineDrums.size(); ++e)
        {
            if (keys[e] != kEngineDrums[e].key) throw std::runtime_error("baked kit order differs from KitMap.h");
            kitData->drums.push_back(parseDrum(bakeTree(kEngineDrums[e].key)));
            if (std::abs(kitData->drums.back().nativeIn - kEngineDrums[e].sizeIn) > 1e-9)
                throw std::runtime_error("baked size differs from KitMap.h for " + std::string(kEngineDrums[e].key));
        }
        for (const auto& info : kDrums)
        {
            if (std::string(kEngineDrums[(size_t) info.engine].key) != info.key
                || std::abs(kEngineDrums[(size_t) info.engine].sizeIn - info.sizeIn) > 1e-9)
                throw std::runtime_error("KitMap.h: drum and engine drum differ for " + std::string(info.key));
        }
        defaultSlots();
        rebuildKit();
        kitLoaded = true;
    }
    catch (const std::exception& e)
    {
        loadError = e.what();
        DBG("Modalis: kit failed to load: " << loadError);
    }

    // The kit cymbals: Cymbalis's presets parsed once, here, off the audio thread, into one library
    // the ten instruments share (one copy of each bake). A preset that fails to load plays nothing
    // and keeps its error (getKitCymbalPresetError).
    cymbalLibrary = cymbalis::PresetLibrary::load(findCymbalPack);
    for (auto& c : cymbals)
    {
        c.instrument = std::make_unique<cymbalis::CymbalInstrument>(cymbalLibrary);
        c.noteMap = std::make_unique<cymbalis::NoteMap>(*c.instrument);
    }
    resetKitCymbals();
    for (auto& c : cymbals)
        if (const int k = c.preset.load(); k >= 0) c.instrument->setPreset(k); // built at prepareToPlay
    cymbalLoader = std::make_unique<CymbalLoader>(*this);
    cymbalLoader->startThread();
}

TympanisProcessor::~TympanisProcessor()
{
    // the loader stops before the instruments go
    if (cymbalLoader != nullptr) cymbalLoader->stopThread(2000);
}

void TympanisProcessor::bindSlot(size_t d)
{
    auto& p = drumParams[d];
    p.tune = drumSettings.raw(pid(d, "tune"));
    p.lug = drumSettings.raw(pid(d, "lug_detune"));
    p.decay = drumSettings.raw(pid(d, "decay"));
    p.strike = slots[d].strikePos ? drumSettings.raw(pid(d, "strike_pos")) : nullptr;
    p.beater = slots[d].strikePos ? nullptr : drumSettings.raw(pid(d, "beater_height"));
    p.hitVar = slots[d].strikePos ? drumSettings.raw(pid(d, "hit_variation")) : nullptr;
    p.size = drumSettings.raw(pid(d, "size"));
    p.shell = drumSettings.raw(pid(d, "shell"));   // null on the roto-toms
    p.level = drumSettings.raw(pid(d, "level"));
    p.pan = drumSettings.raw(pid(d, "pan"));
    p.velSens = drumSettings.raw(pid(d, "vel_sens"));
    p.snares = slots[d].engineOff >= 0 ? drumSettings.raw(pid(d, "snares")) : nullptr;
    p.wire = slots[d].engineOff >= 0 ? drumSettings.raw(pid(d, "wire_tension")) : nullptr;
    p.hoops = drumSettings.raw(pid(d, "hoops"));   // null but on the Snare
    p.heads = hasHeadChoice(slots[d]) ? drumSettings.raw(pid(d, "heads")) : nullptr;
    p.beaterType = slots[d].strikePos ? nullptr : drumSettings.raw(pid(d, "beater"));
    // the Size switch's state is the slot's drum's: a drum put where a bass drum was at 18" starts at 22"
    // (applyParameters sets it again from Size; Kris, 2026-12-12: REAPER crashed in Drum::strike when a drum
    // put in the Snare's slot took the Snare's former piccolo state)
    p.kick18 = false;
}

// The engine kit's fixed settings for the kit's drums (each drum's engine drums by its info).
// The toms' glide amounts: their models' tension glide times this. 1 for every drum since the redone toms
// (Kris, 2026-12-20: glide as fitted to his recordings); from 2026-12-18 the SP models' Tom 4 and Floor Tom 1
// were at 0.5 and Floor Tom 2 at 0.25.
static double kTomGlide(std::string_view) noexcept
{
    return 1.0;
}

void TympanisProcessor::configureKit(Kit& kk)
{
    kk.setWireTone(true);   // the wires coloured by the drum that rattles them (render 99 E)
    // the piccolo rings along with the kit at the Snare's level (Kris, 2026-11-29: it was
    // 4 dB louder, its head and its darker wires)
    for (const auto& info : activeDrums())
        if (typeKey(info) == "snarepic")
        {
            kk.setSymRing(info.engine, Kit::kPiccoloSymRing);
            kk.setSymRing(info.engineOff, Kit::kPiccoloSymRing);
        }
    // a drum's models ring along with the rest of the kit, not with each other (Kris, 2026-11-30:
    // the Snare struck alone was ringing along with itself through its wires-off model)
    for (const auto& info : activeDrums())
    {
        const int es[] = { info.engine, info.engineOff };
        for (const int e : es)
        {
            if (e < 0) continue;
            std::vector<int> twins;
            for (const int t : es)
                if (t >= 0 && t != e) twins.push_back(t);
            if (! twins.empty()) kk.setSymTwins(e, twins);
        }
    }
    // the snares' wires ring a little longer (Kris, 2026-11-30, render 89 A): the wires-on models
    // of the Snare, the piccolo and the Popcorn Snare
    for (const auto& info : activeDrums())
        if (info.engineOff >= 0)
        {
            kk.drum(info.engine).setWireSustain(Drum::kWireSustain);
            // Wire Tension's loose end: each snare the same share of the way toward its own
            // wires-off sound as the Snare at kWireLooseDb (about 62 %; Kris, 2026-11-30: "same
            // thing" for the piccolo and the Popcorn Snare)
            // (the piccolo and the Popcorn Snare: their loose end 16.5 / 18 dB until 2026-12-23, now the Snare's way below)
        }
    // stray long rings evened out (Kris, 2026-11-30; the models as recorded, the plugin's playing):
    for (const auto& info : activeDrums())
    {
        // the Popcorn Snare keeps its 1046 Hz ring as recorded: a 0.35 s cap took something
        // Kris missed (2026-11-30, back to no cap)
        // the piccolo's wires-on model (renders 100 A, 101 A1, 102), as its wires-off model:
        //  - no tension glide (an 11 % bend on the hardest hits, heard once loose wires let the
        //    fundamental ring) and its fundamental's cluster evened, to 1.10 x f_main (the modes
        //    just above outlasted it: the pitch rose 1.7 semitones);
        //  - every hit rings out on its 706-725 Hz mode: the hard heads' 874 / 955 Hz and the rim
        //    shot's 900-1200 Hz at most 0.35 s, the rim shot's fundamental (which the wires damp
        //    on a head hit) at most 0.4 s;
        //  - its second rim shot layer, recorded an octave's tilt brighter than the rest, evened
        //    to its neighbours' balance (400-800 Hz +7.5 dB, 800-1300 Hz -5 dB; the same level)
        // less tension glide on the big toms (Kris, 2026-12-18, renders glide_* B and C): a hit's pitch swung too far.
        // Tom 4 (14") and Floor Tom 1 (16") at half their models' glide (velocity 127: 2.7 -> 1.4 and 2.9 -> 1.5
        // semitones above where it settles), Floor Tom 2 (18") at a quarter (3.1 -> 0.8); Tune still moves it (t^-4)
        if (const double g = kTomGlide(typeKey(info)); g != 1.0)
            kk.drum(info.engine).setGlideAmt(g);
        if (typeKey(info) == "snarepic")
        {
            Drum& pd = kk.drum(info.engine);
            pd.setGlideAmt(0.0);
            pd.setEvenFundamental(true, 1.10);
            for (const Art a : { Art::Head, Art::Rim })
                pd.addRingCap(a, 840.0, 1000.0, 0.35);
            pd.addRingCap(Art::Rim, 900.0, 1200.0, 0.35);
            pd.addRingCap(Art::Rim, 200.0, 290.0, 0.4);
            pd.addLayerGain(Art::Rim, 1, 400.0, 800.0, 7.5);
            pd.addLayerGain(Art::Rim, 1, 800.0, 1300.0, -5.0);
        }
        // the copper snare's rim shots (Kris, 2026-12-13, cap C): its two stray rings, 865 and 994 Hz, rang
        // 5-16 x as long as the modes around them (T60 5-14 s); now at most twice their neighbours' (the
        // hardest rim shot layer's median T60 within a third of an octave), wires on and off. Every other
        // overtone, and the head and cross stick, as before. With faux stereo (Kris, 2026-12-23, "caps 125") 25 % longer:
        // 1.808 -> 2.26 s, 1.68 -> 2.10 s. Faux stereo: the copper's R noise partly L's, as the Snare's (kSnareShare*)
        // the piccolo and the Popcorn Snare in faux stereo (Kris, 2026-12-23): their R noise partly L's, as the Snare's;
        // the four octobans too (faux stereo the same day)
        if (typeKey(info) == "snarepic" || typeKey(info) == "snare4" || typeKey(info).substr(0, 4) == "octo")
            for (const int e : { info.engine, info.engineOff })
                if (e >= 0) kk.drum(e).setNoiseShare(kSnareShareRho0, kSnareShareRho1, kSnareShareTau, kSnareShareRhoB);
        if (typeKey(info) == "snarecu")
            for (const int e : { info.engine, info.engineOff })
                if (e >= 0)
                {
                    kk.drum(e).addRingCap(Art::Rim, 862.8, 868.0, kCopperRingCap865);
                    kk.drum(e).addRingCap(Art::Rim, 991.32, 997.28, kCopperRingCap994);
                    kk.drum(e).setNoiseShare(kSnareShareRho0, kSnareShareRho1, kSnareShareTau, kSnareShareRhoB);
                }
        // the copper snare with its wires on (Kris, 2026-12-15; the wires-off model and every other drum as before):
        //  - the head (render D): its softer layers' overtones from 561 Hz to 3.6 kHz, a third of an octave at a time, no
        //    higher against the fundamental (177-223 Hz) than the hardest layer's + 2 dB (they sounded tinny and nasal at
        //    low velocities); each layer's slot amplitudes (0-0.3 s), the layer's energy kept (its last row); the models
        //    untouched; the hardest layer as before
        //  - the rim shot (render F): the stick on the steel hoop (setRimContact)
        if (typeKey(info) == "snarecu")
        {
            struct G { Art art; int layer; double lo, hi, db; };
            static const G kCopperHead[] = {
                { Art::Head, 1, 707.11, 890.9, -1.99 },
                { Art::Head, 1, 1414.21, 1781.8, -1.21 },
                { Art::Head, 1, 2244.92, 2828.4, -5.38 },
                { Art::Head, 1, 2828.43, 3563.6, -3.17 },
                { Art::Head, 1, 0.00, 1000000.0, 0.06 },
                { Art::Head, 2, 561.23, 707.1, -4.46 },
                { Art::Head, 2, 707.11, 890.9, -0.81 },
                { Art::Head, 2, 1414.21, 1781.8, -5.81 },
                { Art::Head, 2, 0.00, 1000000.0, 0.07 },
                { Art::Head, 3, 561.23, 707.1, -6.62 },
                { Art::Head, 3, 707.11, 890.9, -3.70 },
                { Art::Head, 3, 890.90, 1122.5, -12.00 },
                { Art::Head, 3, 1122.46, 1414.2, -0.45 },
                { Art::Head, 3, 1414.21, 1781.8, -10.70 },
                { Art::Head, 3, 0.00, 1000000.0, 0.45 },
                { Art::Head, 4, 561.23, 707.1, -8.52 },
                { Art::Head, 4, 707.11, 890.9, -4.85 },
                { Art::Head, 4, 890.90, 1122.5, -5.05 },
                { Art::Head, 4, 1122.46, 1414.2, -4.21 },
                { Art::Head, 4, 1414.21, 1781.8, -8.96 },
                { Art::Head, 4, 1781.80, 2244.9, -6.04 },
                { Art::Head, 4, 2244.92, 2828.4, -7.21 },
                { Art::Head, 4, 2828.43, 3563.6, -5.07 },
                { Art::Head, 4, 0.00, 1000000.0, 0.40 },
            };
            for (const auto& g : kCopperHead) kk.drum(info.engine).addLayerGain(g.art, g.layer, g.lo, g.hi, g.db);
            kk.drum(info.engine).setRimContact(kCopperRimTau, kCopperRimCrackDb);
        }
    }
    for (const auto& info : activeDrums())                         // the bass drums: half the air on the wires
    {
        const juce::String k(std::string(typeKey(info)));
        if (k.startsWith("kick")) kk.setWireAir(info.engine, Kit::kWireAirKick);
        // the floor toms and the gong drum: a little less (Kris, 2026-11-29: "10-15% less")
        if (k == "tom5" || k == "tom6" || k == "gong")
        {
            kk.setWireAir(info.engine, Kit::kWireAirLow);
        }
    }
    for (int d = 0; d < kk.numDrums(); ++d)
    {
        kk.drum(d).setVelRangeDb(kVelRangeDb);
        kk.drum(d).setLayerBlend(true);    // smooth between velocity layers (Kris, 2026-11-27)
        kk.drum(d).setRimRing(Drum::kRimRing);   // rim shots drive the drum harder (Kris, 2026-12-05)
        kk.drum(d).setTunePhysics(true);         // Tune moves the decay and glide too (Kris, 2026-12-06)
    }
    applyRowTrims(kk, -1, 0.0);
    // Snare Wire Tension: the wires' share of each mode's damping, from the snares-off model
    for (const auto& info : activeDrums())
    {
        if (info.engineOff >= 0)
            kk.drum(info.engine).setWireShares(wireShares(kitData->drums[(size_t) kk.modelOf(info.engine)], kitData->drums[(size_t) kk.modelOf(info.engineOff)]));
        // the copper snare: its own smooth range, tight 1 .. nearly wires off (Kris, 2026-12-13)
        // the Snare: the same (Kris, 2026-12-22, "like the copper"), its wires-on model fitted onto its wires-off
        // model's tones, slot for slot
        if (info.engineOff >= 0 && typeKey(info) == "snare1" && kitData->drums[(size_t) kk.modelOf(info.engine)].wireTarget)
        {
            Drum& dr = kk.drum(info.engine);
            std::vector<double> t(kSnareTightT0.size()), s(kSnareTightT0.size());
            for (size_t i = 0; i < t.size(); ++i)
            {
                t[i] = std::round(kSnareTightT0[i] / kSnareTightT0.back() * kSnareWireDefault * 1000.0) / 1000.0;
                s[i] = 0.5 * (double) i / (double) (t.size() - 1);
            }
            dr.setWireRange(kitData->drums[(size_t) kk.modelOf(info.engine)].wireTarget.get(), t, s);
            dr.setWireRangeLooseDb(kSnareRangeLooseDb);
            dr.setWireRangeKept(kSnareRangeKept);
            dr.setWireContact(&snareContact());
            dr.setNoiseShare(kSnareShareRho0, kSnareShareRho1, kSnareShareTau, kSnareShareRhoB);
            dr.setWireSustain(1.0);   // the wires as fitted (Kris, 2026-12-22: the 1.15 stretch was the "reverb tail")
        }
        // the piccolo and the Popcorn Snare: the Snare's way (Kris, 2026-12-23), toward their own wires-off models
        if (info.engineOff >= 0 && (typeKey(info) == "snarepic" || typeKey(info) == "snare4"))
        {
            Drum& dr = kk.drum(info.engine);
            std::vector<double> t(kSnareTightT0.size()), s(kSnareTightT0.size());
            for (size_t i = 0; i < t.size(); ++i)
            {
                t[i] = std::round(kSnareTightT0[i] / kSnareTightT0.back() * kSpWireDefault * 1000.0) / 1000.0;
                s[i] = 0.5 * (double) i / (double) (t.size() - 1);
            }
            dr.setWireRange(&kitData->drums[(size_t) kk.modelOf(info.engineOff)], t, s);
            dr.setWireRangeLooseDb(kSnareRangeLooseDb);
            dr.setWireRangeKept(kSnareRangeKept);
            dr.setWireContact(typeKey(info) == "snarepic" ? &piccoloContact() : &popcornContact());
            dr.setWireSustain(1.0);
        }
        if (info.engineOff >= 0 && typeKey(info) == "snarecu")
        {
            // the Snare's way (Kris, 2026-12-23): the tight half of its range (s 0 .. 0.5, t 0 .. 0.237) squeezed into
            // 0 .. kCopperWireDefault; past it the loose wires (copperContact); the wires as fitted (no sustain stretch)
            const size_t nt = (kCopperRangeT.size() + 1) / 2;
            std::vector<double> t(nt), s(nt);
            for (size_t i = 0; i < nt; ++i)
            {
                t[i] = std::round(kCopperRangeT[i] / kCopperRangeT[nt - 1] * kCopperWireDefault * 1000.0) / 1000.0;
                s[i] = 0.5 * (double) i / (double) (nt - 1);
            }
            Drum& dr = kk.drum(info.engine);
            dr.setWireRange(&kitData->drums[(size_t) kk.modelOf(info.engineOff)], t, s);
            dr.setWireContact(&copperContact());
            dr.setWireSustain(1.0);
            // the wires choke the head as they land back, as in the takes (Kris, 2026-12-23; copper_v3.py): its wires-on and
            // wires-off models share one head, so without it loosening could not change the head
            static const Drum::WireChoke copperChoke {};
            dr.setWireChoke(&copperChoke);
            // CALFTONE with the wires on (Kris, 2026-12-13, "split 3"): the drum's own noise darkened by the
            // softer contact, the wires half way to the head's top end
            kk.drum(info.engine).setCalfWireSplit(true, kCopperCalfLocal);
        }
    }
}


// ---------------------------------------------------------------------------------------------
// The kit's drums as slots (the kit builder, Kris 2026-12-10)

int TympanisProcessor::rimRow(int d) const
{
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if (rowsNow[r].drum == d && rowsNow[r].art == Art::Rim) return (int) r;
    return -1;
}

std::vector<DrumInfo> TympanisProcessor::activeDrums() const
{
    std::vector<DrumInfo> v;
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (slotActive[d]) v.push_back(slots[d]);
    return v;
}

std::vector<int> TympanisProcessor::activeDrumIndices() const
{
    std::vector<int> v;
    for (int d = 0; d < kMaxDrums; ++d)
        if (slotActive[(size_t) d]) v.push_back(d);
    return v;
}

int TympanisProcessor::drumCount() const
{
    int n = 0;
    for (bool a : slotActive) n += a ? 1 : 0;
    return n;
}

// Slot d holds a drum of `type` under `key` (its settings' and rows' ids) and `name`; its engine
// drums are set by rebuildKit. Its settings are made for its type (a slot remade as another type
// forgets the old ones: a setting's range is fixed when it is made).
void TympanisProcessor::setSlot(size_t d, const DrumInfo& type, const juce::String& key, const juce::String& name)
{
    if (slotActive[d]) drumSettings.forget(juce::String(slots[d].key) + "_");
    slotKey[d] = key.toStdString();
    slotName[d] = name.toStdString();
    slotType[d] = std::string(typeKey(type));
    slots[d] = type;
    slots[d].key = slotKey[d].c_str();
    slots[d].name = slotName[d].c_str();
    slots[d].type = slotType[d].c_str();
    slotActive[d] = true;
    makeSlotSettings(d);
    bindSlot(d);
    // the new drum's velocity map is the standard one, and so are the audio thread's tables (they kept the old drum's
    // curves and rim shot threshold)
    setVelocityMap((int) d, VelocityMap {});
}

// The default kit: kDrums in slots 0 .. 14, their rows' notes and channels the defaults.
void TympanisProcessor::defaultSlots()
{
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (slotActive[d])
        {
            drumSettings.forget(juce::String(slots[d].key) + "_");
            slotActive[d] = false;
        }
    for (size_t d = 0; d < kDrums.size(); ++d)
        setSlot(d, kDrums[d], kDrums[d].key, kDrums[d].name);
    for (auto& n : slotNotes) n.store(kNoteNone);
    slotDefaultNotes.fill(kNoteNone);
    for (const auto& r : kRows)
    {
        slotNotes[(size_t) (r.drum * kArtsPerDrum + (int) r.art)].store(r.defaultNote);
        slotDefaultNotes[(size_t) (r.drum * kArtsPerDrum + (int) r.art)] = r.defaultNote;
    }
    for (auto& c : drumChannels) c.store(kDefaultMidiChannel);
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) setVelocityMap((int) d, VelocityMap {});
}

juce::String TympanisProcessor::freeKey() const
{
    for (int n = 16;; ++n)
    {
        const juce::String k = "drum" + juce::String(n);
        bool used = false;
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) used = used || (slotActive[d] && slotKey[d] == k.toStdString());
        if (! used) return k;
    }
}

// A note no drum row and no kit cymbal row uses on `channel`: the free notes above the drums' and
// below the kit cymbals' blocks first (65 .. 71), then below the drums (29 down to 0), then the
// spare ones between (54, 55, 56, 58, 33, 34, 39); none (-1) when every one is taken.
int TympanisProcessor::freeNote(int channel) const
{
    const auto used = [&](int note) {
        for (size_t r = 0; r < rowsNow.size(); ++r)
            if (rowNote(r).load() == note && drumChannels[(size_t) rowsNow[r].drum].load() == channel) return true;
        for (int k = 0; k < kNumKitCymbals; ++k)
            if (getKitCymbalChannel(k) == channel)
                for (int row = 0; row < kCymbalRows; ++row)
                    if (getKitCymbalNote(k, row) == note) return true;
        return false;
    };
    std::vector<int> order;
    for (int n = 65; n <= 71; ++n) order.push_back(n);
    for (int n = 29; n >= 0; --n) order.push_back(n);
    for (int n : { 54, 55, 56, 58, 33, 34, 39 }) order.push_back(n);
    for (int n : order)
        if (! used(n)) return n;
    return kNoteNone;
}

// The engine kit for the slots: each active slot's models (one, or the snares' wires-on and -off),
// listed so that the default kit's are the baked models in their order
// (instance i = model i: the kit as before, bit for bit); a model a second time is added after, with
// a salt of its own. Its fixed settings (configureKit), the rows, then the swap: the audio thread
// takes the new kit, rows and slot infos at the start of a block (structureLock), every setting
// applied to it anew (the last values forgotten), the gains snapped. What the old kit rang stops.
void TympanisProcessor::rebuildKit()
{
    if (kitData == nullptr) return;
    struct Use { size_t slot; int which; int model; };
    std::vector<Use> uses;
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (slotActive[d])
        {
            const DrumInfo* type = findDrumType(typeKey(slots[d]));
            const DrumInfo& t = type != nullptr ? *type : slots[d];
            const int ms[2] = { t.engine, t.engineOff };
            for (int w = 0; w < 2; ++w)
                if (ms[w] >= 0) uses.push_back({ d, w, ms[w] });
        }
    std::vector<Kit::Instance> instances;
    std::vector<int> instanceOf(uses.size(), -1);
    // each model's first use, in model order; then the further uses, in slot order
    for (int m = 0; m < (int) kitData->drums.size(); ++m)
        for (size_t u = 0; u < uses.size(); ++u)
            if (uses[u].model == m)
            {
                instanceOf[u] = (int) instances.size();
                instances.push_back({ m, 0 });
                break;
            }
    std::vector<int> count(kitData->drums.size(), 0);
    for (size_t u = 0; u < uses.size(); ++u)
        if (instanceOf[u] < 0)
        {
            instanceOf[u] = (int) instances.size();
            instances.push_back({ uses[u].model, (uint32_t) ++count[(size_t) uses[u].model] * 7919u });
        }
    // the slots' infos with their engine drums, and the rows
    auto newSlots = slots;
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        newSlots[d].engine = newSlots[d].engineOff = -1;
    for (size_t u = 0; u < uses.size(); ++u)
    {
        auto& info = newSlots[uses[u].slot];
        (uses[u].which == 0 ? info.engine : info.engineOff) = instanceOf[u];
    }
    std::vector<NoteRow> newRows;
    std::deque<std::string> newText;
    static const char* const idSuffix[] = { "", "_rim", "_side" };
    static const char* const nameSuffix[] = { "", " Rim Shot", " Side Stick" };
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
        if (slotActive[d])
        {
            // its type's rows: a default kit drum's as kRows has them; an added type's head and rim shot
            bool arts[kArtsPerDrum] = { false, false, false };
            bool fromTable = false;
            for (size_t t = 0; t < kDrums.size(); ++t)
                if (typeKey(slots[d]) == kDrums[t].key)
                {
                    fromTable = true;
                    for (const auto& r : kRows)
                        if (r.drum == (int) t) arts[(int) r.art] = true;
                }
            if (! fromTable) arts[0] = arts[1] = true;
            if (! fromTable && drumKind(slots[d]) == KitKind::snare) arts[2] = true;   // an added snare: its cross stick too
            for (int a = 0; a < kArtsPerDrum; ++a)
                if (arts[a])
                {
                    newText.push_back(slotKey[d] + idSuffix[a]);
                    const char* id = newText.back().c_str();
                    newText.push_back(slotName[d] + nameSuffix[a]);
                    newRows.push_back({ id, newText.back().c_str(), (int) d, (Art) a, slotDefaultNotes[d * kArtsPerDrum + (size_t) a] });
                }
        }
    // the new engine kit, made and prepared here
    auto nk = std::make_unique<Kit>();
    nk->init(kitData.get(), instances);
    {
        // configureKit and the row trims read the slots and rows: the new ones, while building. The audio thread reads
        // them too (applyParameters, the MIDI rows), against the kit it plays: the old one until the swap below. So the
        // lock is held while they are swapped in (a block or so of silence), or it reads the new engine numbers against
        // the old kit (Kris, 2026-12-12: REAPER crashed changing a drum while playing)
        const std::lock_guard<std::recursive_mutex> lockWhileBuilding(structureLock);
        const juce::ScopedValueSetter<bool> building(buildingKit, true);
        std::swap(slots, newSlots);
        std::swap(rowsNow, newRows);
        configureKit(*nk);
        std::swap(slots, newSlots);
        std::swap(rowsNow, newRows);
    }
    if (preparedRate > 0)
    {
        nk->prepare(preparedRate);
        nk->setPool(testThreads > 1 ? &renderPool : nullptr);
    }
    std::unique_ptr<Kit> old;
    {
        const std::lock_guard<std::recursive_mutex> lock(structureLock);
        old = std::move(kit);
        kit = std::move(nk);
        slots = newSlots;
        rowsNow = std::move(newRows);
        rowText.swap(newText);
        for (auto& p : drumParams)
        {
            for (float& v : p.last) v = std::numeric_limits<float>::quiet_NaN();
            p.kick18 = false;   // as applied to the old engines: Size applies it again
        }
        lastBuzz = -1;
        if (preparedRate > 0)
        {
            applyParameters();
            kit->snapGains();
        }
    }
    ++kitVersionNow;
    // the old kit (and the old rows' text) freed here, off the audio thread
}

int TympanisProcessor::addDrum(const juce::String& type, const juce::String& name)
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    const DrumInfo* t = findDrumType(type.toStdString());
    if (t == nullptr || drumCount() >= kMaxDrums) return -1;
    size_t d = 0;
    while (d < (size_t) kMaxDrums && slotActive[d]) ++d;
    if (d >= (size_t) kMaxDrums) return -1;
    // the default kit's drum under its own key when it isn't in the kit (as it was), else a new key
    bool keyUsed = false;
    for (size_t e = 0; e < (size_t) kMaxDrums; ++e) keyUsed = keyUsed || (slotActive[e] && slotKey[e] == t->key);
    bool isDefault = false;
    for (const auto& k : kDrums) isDefault = isDefault || std::string_view(k.key) == t->key;
    const juce::String key = isDefault && ! keyUsed ? juce::String(t->key) : freeKey();
    drumChannels[d].store(kDefaultMidiChannel);
    drumPoses[d] = {};
    for (int a = 0; a < kArtsPerDrum; ++a)
    {
        slotNotes[d * kArtsPerDrum + (size_t) a].store(kNoteNone);
        slotDefaultNotes[d * kArtsPerDrum + (size_t) a] = kNoteNone;
    }
    setSlot(d, *t, key, name.isNotEmpty() ? name : juce::String(t->name));
    // its rows' notes: the default kit's own when its key is the type's, else the next free notes
    for (const auto& r : kRows)
        if (key == r.id || (key + "_rim") == r.id || (key + "_side") == r.id)
        {
            slotNotes[d * kArtsPerDrum + (size_t) r.art].store(r.defaultNote);
            slotDefaultNotes[d * kArtsPerDrum + (size_t) r.art] = r.defaultNote;
        }
    rebuildKit();
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if (rowsNow[r].drum == (int) d && rowNote(r).load() == kNoteNone && key != juce::String(t->key) && notesWhenAdded(*t))
        {
            const int n = freeNote(drumChannels[d].load());
            rowNote(r).store(n);
            slotDefaultNotes[d * kArtsPerDrum + (size_t) rowsNow[r].art] = n;
            rowsNow[r].defaultNote = n;
        }
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if (rowsNow[r].drum == (int) d) clearClashes((int) r);
    return (int) d;
}

bool TympanisProcessor::removeDrum(int d)
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    if (! drumActive(d)) return false;
    drumSettings.forget(juce::String(slots[(size_t) d].key) + "_");
    slotActive[(size_t) d] = false;
    drumPoses[(size_t) d] = {};
    for (int a = 0; a < kArtsPerDrum; ++a) slotNotes[(size_t) (d * kArtsPerDrum + a)].store(kNoteNone);
    rebuildKit();
    if (! drumActive(uiDrum.load()))
        for (int e = 0; e < kMaxDrums; ++e)
            if (drumActive(e)) { uiDrum.store(e); break; }
    return true;
}

bool TympanisProcessor::replaceDrum(int d, const juce::String& type)
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    const DrumInfo* t = findDrumType(type.toStdString());
    if (! drumActive(d) || t == nullptr) return false;
    const juce::String key(slots[(size_t) d].key);
    const juce::String oldName(slots[(size_t) d].name), oldTypeName(findDrumType(typeKey(slots[(size_t) d])) != nullptr ? findDrumType(typeKey(slots[(size_t) d]))->name : "");
    // its name follows the type unless it was renamed
    const juce::String name = oldName == oldTypeName ? juce::String(t->name) : oldName;
    setSlot((size_t) d, *t, key, name);
    rebuildKit();
    return true;
}

int TympanisProcessor::duplicateDrum(int d)
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    if (! drumActive(d)) return -1;
    const juce::String from(slots[(size_t) d].key);
    // its name: the original's with a number, "Tom 3 (2)", the first not in the kit
    juce::String name;
    {
        const juce::String was(slots[(size_t) d].name);
        const juce::String root = was.endsWithChar(')') && was.contains(" (") ? was.upToLastOccurrenceOf(" (", false, false) : was;
        for (int i = 2; i < 100 && name.isEmpty(); ++i)
        {
            const juce::String c = root + " (" + juce::String(i) + ")";
            bool used = false;
            for (int e = 0; e < kMaxDrums; ++e) used = used || (drumActive(e) && juce::String(slots[(size_t) e].name) == c);
            if (! used) name = c;
        }
    }
    const int n = addDrum(juce::String(std::string(typeKey(slots[(size_t) d]))), name);
    if (n < 0) return -1;
    for (auto* s : drumSettings.all())
        if (s->getParameterID().startsWith(juce::String(slots[(size_t) n].key) + "_"))
            if (auto* src = drumSettings.find(from + "_" + s->getParameterID().fromFirstOccurrenceOf(juce::String(slots[(size_t) n].key) + "_", false, false)))
            {
                s->setValueNotifyingHost(src->getValue());
                // the value exactly as the original's (so the two play alike)
                if (auto* r = drumSettings.raw(s->getParameterID()))
                    if (auto* rs = drumSettings.raw(src->getParameterID())) r->store(rs->load());
            }
    setVelocityMap(n, getVelocityMap(d));
    drumChannels[(size_t) n].store(drumChannels[(size_t) d].load());
    drumPoses[(size_t) n] = drumPoses[(size_t) d];   // the editor moves it clear of the original
    return n;
}

void TympanisProcessor::resetKit()
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    drumPoses.fill({});
    defaultSlots();
    rebuildKit();
    uiDrum.store(8);
}

bool TympanisProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TympanisProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    left.assign((size_t) std::max(samplesPerBlock, 32), 0.0);
    right = left;
    // The kit cymbals: each instrument loaded with its preset and prepared at this rate (a new rate
    // stops a ring, the same rate keeps it), its block buffer, its Volume and Pan at their values.
    // One fading out after it was switched off keeps the preset it fades to.
    for (auto& c : cymbals)
    {
        if (c.mode.load() != KitCymbal::Mode::parking)
            if (const int k = c.preset.load(); k >= 0) c.instrument->setPreset(k);
        c.instrument->prepare(sampleRate);
        c.buffer.setSize(2, (int) left.size());
        c.output.prepare(sampleRate, c.values[(size_t) CymbalValue::volumeDb].load(), c.values[(size_t) CymbalValue::pan].load());
    }
    cymbalMainGains.assign(left.size(), 1.0f);
    cymbalMain.reset(sampleRate, 0.02);
    cymbalMain.setCurrentAndTargetValue((float) dbGain(mainParam->load()));
    if (! kitLoaded || kit == nullptr) return;
    preparedRate = sampleRate;
    preparedBlock = samplesPerBlock;
    kit->prepare(sampleRate);
    // one thread unless a test asked for more (setRenderThreadsForTesting)
    if (testThreads > 1)
    {
        dhpool::JobPool::Options o;
        o.threads = testThreads;
        o.periodMs = 1000.0 * samplesPerBlock / sampleRate;
        o.timingSamples = testTimingSamples;
        renderPool.prepare(o);
        kit->setPool(&renderPool);
    }
    else
    {
        kit->setPool(nullptr);
        renderPool.release();
    }
    lastBuzz = -1;
    for (auto& p : drumParams)
    {
        for (float& v : p.last) v = std::numeric_limits<float>::quiet_NaN();
        p.kick18 = false;   // as applied to the old engines: Size applies it again
    }
    applyParameters();
    kit->snapGains();     // start at the set levels, no ramp from unity
}

// The rows' level trims (kRowTrims, and kShellTrims at this Shell Resonance), on the strikes
// that follow: drum d's rows, or every row (d < 0) at shell.
void TympanisProcessor::applyRowTrims(Kit& kk, int d, double shell)
{
    for (const auto& r : rowsNow)
        if (d < 0 || r.drum == d)
        {
            const auto& info = slots[(size_t) r.drum];
            // the trims are its type's (an added drum's rows: its type's rows' trims)
            static const char* const suffix[] = { "", "_rim", "_side" };
            const std::string typeRow = std::string(typeKey(info)) + suffix[(int) r.art];
            const double g = std::pow(10.0, rowTrimDb(typeRow.c_str(), shell) / 20.0);
            for (const int e : { info.engine, info.engineOff })
                if (e >= 0) kk.drum(e).setArtTrim(r.art, g);
        }
}

void TympanisProcessor::applyParameters()
{
    const double main = dbGain(mainParam->load()) * kOutputGain;
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
    {
        auto& p = drumParams[d];
        // the drum's engine drums: one, or the wires-on and wires-off models, which share every
        // setting (Kris, 2026-11-26)
        const int engines[2] = { slots[d].engine, slots[d].engineOff };
        auto each = [&](auto&& f) {
            for (const int e : engines)
                if (e >= 0) f(kit->drum(e));
        };
        auto changed = [&](int i, float v) {
            if (juce::exactlyEqual(v, p.last[i])) return false;
            p.last[i] = v;
            return true;
        };
        if (const float v = p.tune->load(); changed(0, v)) each([&](Drum& dr) { dr.setTune(v); });
        // Lug Detune: the splits and their character together (see kLugDetuneScale)
        if (const float v = p.lug->load(); changed(1, v))
        {
            const double u = v * lugShare(std::string(typeKey(slots[d])).c_str());
            each([&](Drum& dr) {
                dr.setLugDetune(kLugDetuneScale * u);
                dr.setLugCharacter(u);
            });
        }
        if (const float v = p.decay->load(); changed(2, v)) each([&](Drum& dr) { dr.setDecay(v); });
        if (p.strike != nullptr)
            if (const float v = p.strike->load(); changed(3, v)) each([&](Drum& dr) { dr.setStrikePos(v); });
        // a bass drum's Beater Height: lowered, the beater lands nearer the centre (Kris, 2026-11-29)
        if (p.beater != nullptr)
            if (const float v = p.beater->load(); changed(9, v)) each([&](Drum& dr) { dr.setKickStrike(kickStrikeScale(-v)); });
        if (p.hitVar != nullptr)
            if (const float v = p.hitVar->load(); changed(10, v)) each([&](Drum& dr) { dr.setHitVariation(v); });
        // the head's size is the recorded one (Size no longer scales it); Size is the shell's depth
        // (the shell's own modes follow it: Kit::setShellDepth)
        if (const float v = p.size->load(); changed(4, v))
        {
            if (! slots[d].strikePos)
            {
                // a bass drum at 18" (Kris, 2026-12-06, render kick18_D): the prototype's diameter scale
                // (every mode x 22/18, the same ring per cycle: a geometrically similar drum), less air
                // loading on the fundamental's group (x 1.03), and the 22" drum's 18" depth kept (the
                // scaled 14.7" shell deepened: in the model's terms the recorded 18" made 22"); 22" as recorded
                const bool small = v > 0.5f;
                if (small != p.kick18)
                {
                    p.kick18 = small;
                    each([&](Drum& dr) {
                        dr.setSize(small ? 18.0 : -1.0);
                        dr.setAirLoadingPitch(small ? 1.03 : 1.0);
                        dr.setDepth(slots[d].depthIn, small ? slots[d].depthIn * slots[d].sizeIn / 18.0 : slots[d].depthIn);
                    });
                    // its shell's own modes (Shell Resonance) at 18" with 8 lugs (drawn so: Kris, 2026-12-06)
                    for (const int e : engines)
                        if (e >= 0) kit->setShellSize(e, small ? 18.0 : 0.0, small ? 8 : 0);
                }
            }
            else if (slots[d].depth && slots[d].playIn > 0)
            {
                // a type that plays its model at another head diameter (the 8" rack tom: Tom 1's 10"
                // model at 8"; Kris, 2026-12-10, render Tom8_*), as the 18" bass drum: the prototype's
                // diameter scale, less air loading on the fundamental's group (x 1.03), the depth set
                // in the model's terms (v x native / played), the shell's own modes at its size and lugs
                const auto& model = kEngineDrums[(size_t) kit->modelOf(slots[d].engine)];
                double recordedDepth = slots[d].depthIn;
                for (const auto& k : kDrums)
                    if (std::string_view(k.key) == model.key) recordedDepth = k.depthIn;
                const double in = slots[d].playIn;
                each([&](Drum& dr) {
                    dr.setSize(in);
                    dr.setAirLoadingPitch(1.03);
                    dr.setDepth(recordedDepth, v * model.sizeIn / in);
                });
                for (const int e : engines)
                    if (e >= 0) kit->setShellSize(e, in, slots[d].lugs > 0 ? slots[d].lugs : 0);
            }
            else if (slots[d].depth)
            {
                each([&](Drum& dr) { dr.setDepth(slots[d].depthIn, v); });
                for (const int e : engines)
                    if (e >= 0) kit->setShellDepth(e, v);
            }
        }
        // Snare Wire Tension: the wires-on models only (the wires-off ones have no wires on them)
        if (p.wire != nullptr)
            if (const float v = p.wire->load(); changed(5, v))
            {
                kit->drum(slots[d].engine).setWireTension(v);
            }
        // the Snares switch: off, the snare rings along with the kit at kWiresOffSym (its ring and
        // buzz very low; Kris, 2026-11-29)
        if (p.snares != nullptr)
            if (const float v = p.snares->load(); changed(8, v))
                for (const int e : engines)
                    if (e >= 0) kit->setSymDrive(e, v > 0.5f ? 1.0 : Kit::kWiresOffSym);
        // Snare Wood Hoops: the Snare's two models (their cross sticks strike the wood from the
        // next hit); the piccolo has die-cast hoops
        if (p.hoops != nullptr)
            if (const float v = p.hoops->load(); changed(7, v))
            {
                if (hasTomWoodHoops(slots[d]))
                    kit->drum(slots[d].engine).setWoodHoops(v > 0.5f, Drum::kWoodTonePurple);
                else
                {
                    kit->drum(slots[d].engine).setWoodHoops(v > 0.5f);
                    kit->drum(slots[d].engineOff).setWoodHoops(v > 0.5f);
                }
            }
        // Heads: CALFTONE on every model of the drum, modelled physically (Drum::setCalf), from the next hit
        if (p.heads != nullptr)
            if (const float v = p.heads->load(); changed(11, v)) each([&](Drum& dr) { dr.setCalf(v > 0.5f, Drum::kCalfHead); });
        // a bass drum's Beater: FELT, the fleece ball's contact modelled (Drum::setFeltBeater), from the next hit
        if (p.beaterType != nullptr)
            if (const float v = p.beaterType->load(); changed(12, v)) each([&](Drum& dr) { dr.setFeltBeater(v > 0.5f); });
        // Shell Resonance: both models of a snare; the hot rows' trims follow it (kShellTrims)
        if (p.shell != nullptr)
            if (const float v = p.shell->load(); changed(6, v))
            {
                for (const int e : engines)
                    if (e >= 0) kit->setShellResonance(e, v);
                applyRowTrims(*kit, (int) d, v);
            }
        // level, and pan as the player hears it: both channels at any pan, the far one 4 dB down at
        // hard pan, a little later and duller (Kit::setDrumImage; Kris, 2026-11-27, render 59 A)
        const double g = dbGain(p.level->load()) * main;
        for (const int e : engines)
            if (e >= 0) kit->setDrumImage(e, g, p.pan->load());
    }
    const float b = buzzParam->load();
    // Snare Buzz 0 .. 1 drives the engine's 0 .. 1.1: the default 0.5 is the engine's 0.55 (Kris,
    // 2026-11-29, render 102 D: "too much at default", reined in from 2.0, render 99 E)
    if (! juce::exactlyEqual(b, lastBuzz)) { kit->setSnareBuzz(kBuzzScale * b); lastBuzz = b; }
}

// A note on a channel belongs to at most one drum row (the kit cymbals' notes are Cymbalis's, apart).
void TympanisProcessor::clearClashes(int keepRow)
{
    const int note = rowNote((size_t) keepRow).load();
    if (note < 0) return;
    const int ch = drumChannels[(size_t) rowsNow[(size_t) keepRow].drum].load();
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if ((int) r != keepRow && rowNote(r).load() == note && drumChannels[(size_t) rowsNow[r].drum].load() == ch)
            rowNote(r).store(kNoteNone);
}

// MIDI learn replaces (Kris, 2026-12-14: "if something is learned, the existing sound on that note no longer
// plays, it gets replaced"). A learn takes the block's first note-on (on any channel), so before the block plays:
// the drum rows and kit cymbal rows on that channel and note lose it, the learner's own other rows too (a kit
// cymbal's note map strikes every row on a note), and when the learn moves the learner to another channel, its
// other notes take their places there the same way (it keeps its notes, as a drum moved by learn always did).
// The learn itself then happens where it always did (the drums' loop, the kit cymbal's note map). Between drums
// alone the note rule did this already (clearClashes). Note boxes and map files are unchanged: there a drum
// and a kit cymbal may still share a note.
void TympanisProcessor::claimLearnedNote(const juce::MidiBuffer& midi) noexcept
{
    const int drumRow = learnRow.load();
    int cym = -1;
    for (size_t k = 0; k < cymbals.size() && cym < 0; ++k)
        if (cymbals[k].noteMap->midiLearnSlot() >= 0) cym = (int) k;
    if (drumRow < 0 && cym < 0) return;
    int ch = 0, note = -1; // the learn's note-on: the block's first (velocity above 0)
    for (const auto meta : midi)
        if (meta.numBytes >= 3 && (meta.data[0] & 0xf0) == 0x90 && (meta.data[2] & 0x7f) != 0)
        {
            ch = (meta.data[0] & 0x0f) + 1;
            note = meta.data[1] & 0x7f;
            break;
        }
    if (note < 0) return;
    if (drumRow >= 0 && kitLoaded && kit != nullptr && (size_t) drumRow < rowsNow.size())
    {
        // a drum's row (the drums learn first): the note rule clears the other drum rows when the drums' loop sets it
        const int drum = rowsNow[(size_t) drumRow].drum;
        clearCymbalNotes(ch, note, -1);
        if (drumChannels[(size_t) drum].load() != ch)
            for (size_t r = 0; r < rowsNow.size(); ++r)
                if (rowsNow[r].drum == drum && (int) r != drumRow)
                    if (const int other = rowNote(r).load(); other >= 0) clearCymbalNotes(ch, other, -1);
        return;
    }
    if (cym < 0) return;
    // a kit cymbal's row: only when it takes note-ons this block (on, its preset built), as renderKitCymbal
    auto& c = cymbals[(size_t) cym];
    const int chosen = c.preset.load();
    if (! c.on.load() || chosen < 0 || c.instrument->playingPreset() != chosen) return;
    auto& nm = *c.noteMap;
    const int slot = nm.midiLearnSlot(), set = notePreset(cym);
    const bool moves = nm.midiChannel() != ch;
    for (int t = 0; t < cymbalis::kNumSlots; ++t)
        if (t != slot && nm.slotNote(set, t) == note) nm.setSlotNote(set, t, -1);
    clearDrumNotes(ch, note);
    clearCymbalNotes(ch, note, cym);
    if (moves)
        for (int t = 0; t < cymbalis::kNumSlots; ++t)
            if (const int other = nm.slotNote(set, t); t != slot && other >= 0)
            {
                clearDrumNotes(ch, other);
                clearCymbalNotes(ch, other, cym);
            }
}

void TympanisProcessor::clearDrumNotes(int channel, int note) noexcept
{
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if (rowNote(r).load() == note && drumChannels[(size_t) rowsNow[r].drum].load() == channel)
            rowNote(r).store(kNoteNone);
}

void TympanisProcessor::clearCymbalNotes(int channel, int note, int keepCymbal) noexcept
{
    for (size_t k = 0; k < cymbals.size(); ++k)
    {
        auto& nm = *cymbals[k].noteMap;
        if ((int) k == keepCymbal || nm.midiChannel() != channel) continue;
        const int set = notePreset((int) k);
        for (int t = 0; t < cymbalis::kNumSlots; ++t)
            if (nm.slotNote(set, t) == note) nm.setSlotNote(set, t, -1);
    }
}

void TympanisProcessor::setRowNote(int row, int note)
{
    if (note < 0) { rowNote((size_t) row).store(kNoteNone); return; }
    rowNote((size_t) row).store(juce::jlimit(0, 127, note));
    clearClashes(row);
}

void TympanisProcessor::setMidiChannel(int ch)
{
    ch = juce::jlimit(1, 16, ch);
    midiChannel.store(ch);
    for (auto& c : drumChannels) c.store(ch);                        // the drums only: each kit cymbal has its own (Kris, 2026-12-08)
    for (size_t r = 0; r < rowsNow.size(); ++r) clearClashes((int) r); // in row order: the first keeps a note
}

void TympanisProcessor::setDrumChannel(int drum, int ch)
{
    drumChannels[(size_t) drum].store(juce::jlimit(1, 16, ch));
    for (size_t r = 0; r < rowsNow.size(); ++r)
        if (rowsNow[r].drum == drum) clearClashes((int) r);              // the drum moved keeps its notes
}

// A preset chosen keeps the kit cymbal's note map (its notes, its sticks per preset), its chain
// switches per preset and its five values, as a preset chosen in Cymbalis does.
void TympanisProcessor::setKitCymbalPreset(int k, int preset)
{
    cymbals[(size_t) k].preset.store(preset < 0 ? -1 : juce::jlimit(0, cymbalis::kNumPresets - 1, preset));
    keepSelectedKitCymbal();
}

juce::String TympanisProcessor::getKitCymbalPresetError(int k) const
{
    const int preset = cymbals[(size_t) k].preset.load();
    return preset < 0 ? juce::String() : juce::String(cymbals[(size_t) k].instrument->presetError(preset));
}

int TympanisProcessor::getKitCymbalNote(int k, int row) const
{
    return cymbals[(size_t) k].noteMap->slotNote(notePreset(k), row);
}

void TympanisProcessor::setKitCymbalNote(int k, int row, int note)
{
    cymbals[(size_t) k].noteMap->setSlotNote(notePreset(k), row, note < 0 ? -1 : note);
}

int TympanisProcessor::getKitCymbalPresetNote(int k, int preset, int row) const
{
    return cymbals[(size_t) k].noteMap->slotNote(juce::jlimit(0, cymbalis::kNumPresets - 1, preset), row);
}

void TympanisProcessor::setKitCymbalPresetNote(int k, int preset, int row, int note)
{
    cymbals[(size_t) k].noteMap->setSlotNote(preset, row, note < 0 ? -1 : note);
}

cymbalis::Stick TympanisProcessor::getKitCymbalStick(int k, int row) const
{
    return cymbals[(size_t) k].noteMap->slotStick(notePreset(k), row);
}

// As Cymbalis's note map: TIP or SHOULDER, on a row its preset offers the choice on, kept for that preset.
void TympanisProcessor::setKitCymbalStick(int k, int row, cymbalis::Stick stick)
{
    cymbals[(size_t) k].noteMap->setSlotStick(notePreset(k), row, stick);
}

bool TympanisProcessor::getKitCymbalChain(int k) const
{
    const auto& in = *cymbals[(size_t) k].instrument;
    const int preset = cymbals[(size_t) k].preset.load();
    return preset >= 0 && in.presetHasChain(preset) && in.chainOn(preset);
}

// As in Cymbalis, each preset keeps its own switch (the instrument holds one per preset).
void TympanisProcessor::setKitCymbalChain(int k, bool on)
{
    const int preset = cymbals[(size_t) k].preset.load();
    if (preset >= 0) cymbals[(size_t) k].instrument->setChainOn(preset, on);
}

void TympanisProcessor::setKitCymbalValue(int k, CymbalValue v, float x)
{
    const auto& info = kCymbalValues[(size_t) v];
    cymbals[(size_t) k].values[(size_t) v].store(juce::jlimit(info.min, info.max, std::isfinite(x) ? x : info.def));
}

// The default kit cymbals: each with its default MIDI (General MIDI on channel 10, KitCymbals.h),
// Cymbalis's default sticks, every chain off, its five values at their defaults.
void TympanisProcessor::resetKitCymbals()
{
    for (size_t k = 0; k < cymbals.size(); ++k)
    {
        const auto& info = kKitCymbals[k];
        auto& c = cymbals[k];
        auto& nm = *c.noteMap;
        c.on.store(info.on);
        c.preset.store(cymbalPresetIndex(info.preset));
        nm.cancelMidiLearn();
        resetKitCymbalMidi((int) k);
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            for (int r = 0; r < kCymbalRows; ++r)
                if (cymbalis::hasStickChoice(p, r)) nm.setSlotStick(p, r, cymbalis::kPresets[(size_t) p].slots[(size_t) r].defaultStick);
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            if (c.instrument->presetHasChain(p)) c.instrument->setChainOn(p, false);
        for (size_t v = 0; v < kCymbalValues.size(); ++v) c.values[v].store(kCymbalValues[v].def);
    }
    keepSelectedKitCymbal();
}

// A kit cymbal's default MIDI: its channel (KitCymbals.h; 10 for kit cymbals 1-9, General MIDI), the
// pedal on CC 1 (as Cymbalis), its default notes in both note sets (kitCymbalDefaultNote).
void TympanisProcessor::resetKitCymbalMidi(int k)
{
    auto& nm = *cymbals[(size_t) k].noteMap;
    nm.setMidiChannel(kKitCymbals[(size_t) k].channel);
    nm.setPedalCc(kDefaultPedalCc);
    for (int p = 0; p < cymbalis::kNumPresets; ++p)
        for (int r = 0; r < kCymbalRows; ++r)
            nm.setSlotNote(p, r, kitCymbalDefaultNote(k, p, r));
}

juce::var TympanisProcessor::kitCymbalsMap() const
{
    return cymbalsMapVar([this](int k) { return getKitCymbalChannel(k); },
                         [this](int k) { return getKitCymbalPedalCc(k); },
                         [this](int k, int p, int r) { return getKitCymbalPresetNote(k, p, r); });
}

// A map's "cymbals" part, through the kit cymbals' setters (Cymbalis's ranges: channel 1 .. 16,
// CC 1 .. 127, notes 0 .. 127). A null note is none. What the part lacks takes its default (a kit
// cymbal, a value; a version 1 map has no part: every kit cymbal's default MIDI). Each value is set
// once, so the audio thread never plays a default between the old value and the new.
void TympanisProcessor::applyKitCymbalsMap(const juce::var& part)
{
    for (int k = 0; k < kNumKitCymbals; ++k)
    {
        const auto c = part.getProperty(kKitCymbals[(size_t) k].key, juce::var());
        const auto notes = c.getProperty("notes", juce::var());
        setKitCymbalChannel(k, (int) c.getProperty("channel", kKitCymbals[(size_t) k].channel));
        setKitCymbalPedalCc(k, (int) c.getProperty("pedal_cc", kDefaultPedalCc));
        // every row of each note set: its note in the map where the map has one, else its default
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            if (p == 0 || cymbalis::kPresets[(size_t) p].ownNotes)
                for (int r = 0; r < kCymbalRows; ++r)
                {
                    const auto key = juce::String(cymbalis::session::noteKey(p, r));
                    const auto n = notes.getProperty(key, noteVar(kitCymbalDefaultNote(k, p, r)));
                    setKitCymbalPresetNote(k, p, r, n.isVoid() ? -1 : (int) n);
                }
    }
}

// The map as loaded or saved, from a session saved before the kit cymbals were in the maps (a
// version 1 text): its drums, with the kit cymbals' MIDI as the session opened them, so the PRESET
// box's " *" shows as it did then.
juce::String TympanisProcessor::upgradedMapBase(const juce::String& base) const
{
    auto v = juce::JSON::parse(base);
    auto* o = v.getDynamicObject();
    if (o == nullptr || o->hasProperty("cymbals")) return base;
    o->setProperty("version", kMapVersion);
    o->setProperty("cymbals", kitCymbalsMap());
    return juce::JSON::toString(v);
}

juce::String TympanisProcessor::mapToJson() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty("format", kMapFormat);
    root->setProperty("version", kMapVersion);
    root->setProperty("channel", midiChannel.load());
    auto* chans = new juce::DynamicObject();
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d]) chans->setProperty(slots[d].key, drumChannels[d].load());
    root->setProperty("drum_channels", juce::var(chans));
    auto* notes = new juce::DynamicObject();
    for (size_t r = 0; r < rowsNow.size(); ++r)
    {
        const int n = rowNote(r).load();
        notes->setProperty(rowsNow[r].id, n < 0 ? juce::var() : juce::var(n));
    }
    root->setProperty("notes", juce::var(notes));
    root->setProperty("cymbals", kitCymbalsMap());
    return juce::JSON::toString(juce::var(root));
}

// GENERAL MIDI: the drums' General MIDI notes on channel 10, and every kit cymbal's default MIDI
// (kit cymbals 1-9 on channel 10 with General MIDI's cymbal notes, KitCymbals.h).
juce::String TympanisProcessor::generalMidiJson()
{
    auto* root = new juce::DynamicObject();
    root->setProperty("format", kMapFormat);
    root->setProperty("version", kMapVersion);
    root->setProperty("channel", kDefaultMidiChannel);
    auto* chans = new juce::DynamicObject();
    for (const auto& d : kDrums) chans->setProperty(d.key, kDefaultMidiChannel);
    root->setProperty("drum_channels", juce::var(chans));
    auto* notes = new juce::DynamicObject();
    for (const auto& r : kRows) notes->setProperty(r.id, r.defaultNote < 0 ? juce::var() : juce::var(r.defaultNote));
    root->setProperty("notes", juce::var(notes));
    root->setProperty("cymbals", cymbalsMapVar([](int k) { return kKitCymbals[(size_t) k].channel; },
                                               [](int) { return kDefaultPedalCc; },
                                               [](int k, int p, int r) { return kitCymbalDefaultNote(k, p, r); }));
    return juce::JSON::toString(juce::var(root));
}

// GENERAL MIDI for the kit as it is: the default kit's (generalMidiJson) with every drum the kit
// builder added on channel 10 with its rows' default notes.
juce::String TympanisProcessor::generalMidiJsonNow() const
{
    auto v = juce::JSON::parse(generalMidiJson());
    if (auto* o = v.getDynamicObject())
    {
        auto* chans = o->getProperty("drum_channels").getDynamicObject();
        auto* notes = o->getProperty("notes").getDynamicObject();
        for (const auto& d : activeDrums())
            if (chans != nullptr && ! chans->hasProperty(d.key)) chans->setProperty(d.key, kDefaultMidiChannel);
        for (const auto& r : rowsNow)
            if (notes != nullptr && ! notes->hasProperty(r.id)) notes->setProperty(r.id, r.defaultNote < 0 ? juce::var() : juce::var(r.defaultNote));
    }
    return juce::JSON::toString(v);
}

bool TympanisProcessor::applyMapJson(const juce::String& json)
{
    const auto v = juce::JSON::parse(json);
    if (v.getProperty("format", "").toString() != kMapFormat) return false;
    const auto notes = v.getProperty("notes", juce::var()), chans = v.getProperty("drum_channels", juce::var());
    if (! notes.isObject()) return false;
    const int all = juce::jlimit(1, 16, (int) v.getProperty("channel", kDefaultMidiChannel));
    midiChannel.store(all);
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
        drumChannels[d].store(juce::jlimit(1, 16, (int) chans.getProperty(slots[d].key, all)));
    for (size_t r = 0; r < rowsNow.size(); ++r)
    {
        const auto n = notes.getProperty(rowsNow[r].id, juce::var());
        rowNote(r).store(n.isVoid() || (int) n < 0 ? kNoteNone : juce::jlimit(0, 127, (int) n));
    }
    for (size_t r = 0; r < rowsNow.size(); ++r) clearClashes((int) r);   // the drum rows only: cymbal notes are never cleared
    applyKitCymbalsMap(v.getProperty("cymbals", juce::var()));
    return true;
}

void TympanisProcessor::useGeneralMidi()
{
    applyMapJson(generalMidiJsonNow());
    mapNameNow = "General MIDI";
    mapFileNow = juce::File();
    mapBase = mapToJson();
}

bool TympanisProcessor::saveMapFile(const juce::File& f)
{
    const auto json = mapToJson();
    if (! f.replaceWithText(json)) return false;
    mapNameNow = f.getFileNameWithoutExtension();
    mapFileNow = f;
    mapBase = json;
    return true;
}

bool TympanisProcessor::loadMapFile(const juce::File& f)
{
    if (! f.existsAsFile() || ! applyMapJson(f.loadFileAsString())) return false;
    mapNameNow = f.getFileNameWithoutExtension();
    mapFileNow = f;
    mapBase = mapToJson();
    return true;
}

juce::String TympanisProcessor::mapName() const { return mapNameNow; }
juce::File TympanisProcessor::mapFile() const { return mapFileNow; }
bool TympanisProcessor::mapModified() const { return mapToJson() != mapBase; }

void TympanisProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n == 0) return;
    // the kit's drums are being swapped (rebuildKit, between blocks): this block is silent
    std::unique_lock<std::recursive_mutex> lock(structureLock, std::try_to_lock);
    if (! lock.owns_lock()) return;
    claimLearnedNote(midi); // a learn's note replaces what played it (before anything plays)
    if (kitLoaded && kit != nullptr) renderDrums(buffer, midi);
    // then the kit cymbals, one after another on this thread, added to the drums
    renderCymbals(buffer, midi, n);
}

void TympanisProcessor::renderDrums(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const int n = buffer.getNumSamples();
    applyParameters();

    const int cap = (int) left.size();
    const int nch = buffer.getNumChannels();
    auto renderTo = [&](int from, int to) {
        while (from < to)
        {
            const int len = std::min(to - from, cap);
            kit->renderStereo(left.data(), right.data(), len);
            if (nch >= 2)
            {
                float* l = buffer.getWritePointer(0, from);
                float* r = buffer.getWritePointer(1, from);
                for (int i = 0; i < len; ++i) { l[i] = (float) left[(size_t) i]; r[i] = (float) right[(size_t) i]; }
            }
            else if (nch == 1)
            {
                // mono output: (L + R) / 2, so centre-panned drums keep their level
                float* m = buffer.getWritePointer(0, from);
                for (int i = 0; i < len; ++i) m[i] = (float) ((left[(size_t) i] + right[(size_t) i]) * 0.5);
            }
            from += len;
        }
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isNoteOn()) continue;                                      // note-offs: drums ring on
        const int channel = msg.getChannel();
        const int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > pos) { renderTo(pos, at); pos = at; }
        const int note = msg.getNoteNumber();
        // MIDI learn takes the channel too (Kris, 2026-12-09: any drum on any channel): the next note-on
        // on any channel sets the row's note and moves its drum to that channel (all its rows, their
        // notes kept); the note rule then clears any other drum row on that channel and note
        int learning = learnRow.load();
        if (learning >= 0 && learnRow.compare_exchange_strong(learning, -1))
        {
            const int drum = rowsNow[(size_t) learning].drum;
            if (drumChannels[(size_t) drum].load() != channel)
                setDrumChannel(drum, channel);
            setRowNote(learning, note);                                       // then it plays
        }
        for (size_t r = 0; r < rowsNow.size(); ++r)
            if (rowNote(r).load() == note && drumChannels[(size_t) rowsNow[r].drum].load() == channel)
            {
                const auto& dp = drumParams[(size_t) rowsNow[r].drum];
                const auto& info = slots[(size_t) rowsNow[r].drum];
                // the velocity map (VelocityMap.h): a head note at its rim-shot threshold and up plays
                // the rim shot at that velocity; the strength curve, then Velocity Sensitivity, give
                // the velocity the drum is struck with; the strike curve moves where it lands
                const auto& vt = velTables[(size_t) rowsNow[r].drum];
                const int vin = juce::jlimit(1, 127, (int) msg.getVelocity());
                if (const int from = vt.rimFrom.load(std::memory_order_relaxed);
                    from > 0 && rowsNow[r].art == Art::Head && rimRow(rowsNow[r].drum) >= 0 && vin >= from)
                    r = (size_t) rimRow(rowsNow[r].drum);
                const float played = vt.strengthOn.load(std::memory_order_relaxed) ? vt.strength[(size_t) vin].load(std::memory_order_relaxed)
                                                                                   : msg.getFloatVelocity();
                const float s = dp.velSens->load();
                const float v = kVelocityFloor + s * (played - kVelocityFloor);
                // the Snares switch picks the model a new hit plays; what rings keeps ringing
                const bool off = dp.snares != nullptr && dp.snares->load() < 0.5f;
                const int e = off ? info.engineOff : info.engine;
                if (e < 0) break;                                             // no such model: nothing to play
                if (dp.strike != nullptr && vt.strikeOn.load(std::memory_order_relaxed))
                    kit->drum(e).setStrikePos(juce::jlimit(0.0f, VelocityMap::kStrikeMax,
                                                          dp.strike->load() + vt.strike[(size_t) vin].load(std::memory_order_relaxed)));
                else if (dp.strike != nullptr)
                    kit->drum(e).setStrikePos(dp.strike->load()); // after a curve: back on the knob
                kit->strike(e, v, rowsNow[r].art);
                // where it landed, for the editor's drawing (Hit Variation)
                pushHit((int) r, v, (float) kit->drum(e).lastStrikePos(), (float) kit->drum(e).lastStrikeAngle(), vin);
                break;                                                        // a note on a channel has at most one row
            }
    }
    renderTo(pos, n);
}

// The kit cymbals' block, after the drums' (docs/ENGINE.md, "The kit cymbals (plugin)"). Each
// kit cymbal that is on renders its whole block in turn (in pieces of the prepared block size if
// the host's block is longer): its instrument's block, its note-ons and the pedal CC placed at their
// samples, then Cymbalis's Volume and Pan (CymbalOutput.h), then Main Volume, added to the output.
// Not under the drums' fixed output gain (kOutputGain): each cymbal enters the mix at the level
// Cymbalis plays it (Kris, 2026-12-08). A kit cymbal that is silent (exact zeros) adds nothing, so
// with no cymbal struck the drums reach the output bit for bit as without cymbals. Nothing here
// allocates, frees or locks.
void TympanisProcessor::renderCymbals(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int n) noexcept
{
    // On, off, a preset chosen: what each kit cymbal does this block (see KitCymbal).
    for (auto& c : cymbals)
    {
        auto& in = *c.instrument;
        const int chosen = c.preset.load();
        const bool want = c.on.load() && chosen >= 0;
        switch (c.mode.load())
        {
            case KitCymbal::Mode::idle:
                if (want)
                {
                    if (in.presetIndex() != chosen) in.setPreset(chosen);
                    c.waitPreset = in.playingPreset() != chosen;
                    c.output.snap(c.values[(size_t) CymbalValue::volumeDb].load(), c.values[(size_t) CymbalValue::pan].load());
                    c.mode.store(KitCymbal::Mode::playing);
                }
                break;
            case KitCymbal::Mode::playing:
                if (! want)
                {
                    if (c.silent) { c.mode.store(KitCymbal::Mode::idle); break; }
                    // switched off while ringing: the instrument goes over to a preset it never plays (the
                    // first that is neither the playing one nor the one chosen), so the ringing cymbal
                    // fades out over 30 ms as at any preset switch; then it is left idle
                    const int playing = in.playingPreset();
                    c.parkPreset = 0;
                    while (c.parkPreset == playing || c.parkPreset == in.presetIndex()) ++c.parkPreset;
                    in.setPreset(c.parkPreset);
                    c.mode.store(KitCymbal::Mode::parking);
                }
                else if (in.presetIndex() != chosen)
                    in.setPreset(chosen);   // a preset chosen while on: switched as in Cymbalis (the last one fades)
                break;
            case KitCymbal::Mode::parking:
                if (want)
                {
                    in.setPreset(chosen);
                    c.waitPreset = in.playingPreset() != chosen;
                    c.mode.store(KitCymbal::Mode::playing);
                }
                else if (in.playingPreset() == c.parkPreset && c.silent)
                    c.mode.store(KitCymbal::Mode::idle);
                break;
        }
    }

    const int nch = buffer.getNumChannels();
    const int cap = (int) cymbalMainGains.size();
    cymbalMain.setTargetValue((float) dbGain(mainParam->load()));
    for (int from = 0; from < n; from += cap)
    {
        const int len = std::min(n - from, cap);
        // Main Volume, ramped as the drums' levels ramp (no zipper noise)
        for (int i = 0; i < len; ++i) cymbalMainGains[(size_t) i] = cymbalMain.getNextValue();
        float* outL = nch >= 1 ? buffer.getWritePointer(0, from) : nullptr;
        float* outR = nch >= 2 ? buffer.getWritePointer(1, from) : nullptr;
        for (auto& c : cymbals)
            if (c.mode.load() != KitCymbal::Mode::idle) renderKitCymbal(c, midi, from, len, n, nch, outL, outR);
    }
}

void TympanisProcessor::renderKitCymbal(KitCymbal& c, const juce::MidiBuffer& midi, int from, int len, int total, int nch,
                                        float* outL, float* outR) noexcept
{
    auto& in = *c.instrument;
    // the block: this kit cymbal's preallocated buffer, len samples (referring to it allocates nothing)
    juce::AudioBuffer<float> block(c.buffer.getArrayOfWritePointers(), 2, len);
    float* bl = block.getWritePointer(0);
    float* br = block.getWritePointer(1);
    const auto value = [&c](CymbalValue v) { return c.values[(size_t) v].load(); };
    in.beginBlock(bl, br, len, { (double) value(CymbalValue::velocitySensitivity), (double) value(CymbalValue::blend1),
                                      (double) value(CymbalValue::blend2) });
    const bool playing = c.mode.load() == KitCymbal::Mode::playing;
    const int chosen = c.preset.load();
    if (c.waitPreset && in.playingPreset() == chosen) c.waitPreset = false;
    const bool strikes = playing && ! c.waitPreset;
    // Its MIDI exactly as Cymbalis's (its own note map): the note-ons on its channel strike every row
    // of its preset on that note (MIDI learn first), the pedal CC on any channel moves the pedal. While
    // it fades out after being switched off nothing reaches it; while it waits for its preset to be
    // built the pedal does (the new cymbal takes the pedal where it is) and the notes don't.
    auto& nm = *c.noteMap;
    nm.beginBlock();
    for (const auto meta : midi)
    {
        // raw bytes, as Cymbalis's shell reads them (a long sysex event never allocates): note-ons with
        // a velocity above 0 and control changes count, note-offs and the rest do nothing to cymbals.
        // An event at or past the block's end lands at its end, as the drums' do.
        if (meta.numBytes < 3 || ! playing) continue;
        const int at = juce::jlimit(0, total, meta.samplePosition) - from;
        if (at < 0 || at > len || (at == len && from + len < total)) continue;
        const juce::uint8* d = meta.data;
        if ((d[0] & 0xf0) == 0xb0)
            nm.controlChange(d[1] & 0x7f, d[2] & 0x7f, at);
        else if ((d[0] & 0xf0) == 0x90 && (d[2] & 0x7f) != 0 && strikes)
        {
            // MIDI learn takes the channel too (Kris, 2026-12-09: any cymbal on any channel). Cymbalis's
            // note map learns only on its own channel, so a learn's note-on on another channel first
            // moves the kit cymbal there (all its rows, their notes kept); the note map then learns the
            // note for its preset's note set and plays it, as on its own channel.
            const int ch = (d[0] & 0x0f) + 1;
            if (nm.midiLearnSlot() >= 0 && ch != nm.midiChannel())
            {
                nm.setMidiChannel(ch);
                nm.beginBlock(); // the block's channel (and the pedal CC, unchanged)
            }
            nm.noteOn(ch, d[1] & 0x7f, d[2] & 0x7f, at);
        }
    }
    // no cymbal playing: silence, cleared through the buffer, as Cymbalis's shell does
    if (! in.isPlaying()) block.clear(0, len);
    in.endBlock();
    // its hits for the editor, with the kit cymbal (this thread is its instrument's FIFO's one reader)
    {
        cymbalis::HitEvent h;
        while (in.popHit(h)) pushCymbalHit((int) (&c - cymbals.data()), h);
    }
    bool silent = true;
    for (int i = 0; i < len && silent; ++i) silent = std::fpclassify(bl[i]) == FP_ZERO && std::fpclassify(br[i]) == FP_ZERO;
    c.silent = silent;
    c.output.process(block, bl, br, len, value(CymbalValue::volumeDb), value(CymbalValue::pan));
    if (silent) return;
    const float* g = cymbalMainGains.data();
    if (nch >= 2)
        for (int i = 0; i < len; ++i)
        {
            outL[i] += bl[i] * g[i];
            outR[i] += br[i] * g[i];
        }
    else if (nch == 1)
        for (int i = 0; i < len; ++i) outL[i] += (bl[i] + br[i]) * 0.5f * g[i]; // mono: (L + R) / 2, as the drums
}

void TympanisProcessor::pushHit(int row, float velocity, float rpos, float angle, int velocityIn) noexcept
{
    const auto scope = hitFifo.write(1);
    if (scope.blockSize1 > 0)
        hitBuffer[(size_t) scope.startIndex1] = { (std::int8_t) row, velocity, rpos, angle, (std::uint8_t) juce::jlimit(0, 127, velocityIn) };
}

bool TympanisProcessor::popHit(HitEvent& e) noexcept
{
    const auto scope = hitFifo.read(1);
    if (scope.blockSize1 <= 0) return false;
    e = hitBuffer[(size_t) scope.startIndex1];
    return true;
}

void TympanisProcessor::clearHits() noexcept
{
    HitEvent e;
    while (popHit(e)) {}
    CymbalHitEvent c;
    while (popCymbalHit(c)) {}
}

void TympanisProcessor::pushCymbalHit(int kitCymbal, const cymbalis::HitEvent& h) noexcept
{
    const auto scope = cymbalHitFifo.write(1);
    if (scope.blockSize1 > 0)
        cymbalHitBuffer[(size_t) scope.startIndex1] = { (std::int8_t) kitCymbal, h };
}

bool TympanisProcessor::popCymbalHit(CymbalHitEvent& e) noexcept
{
    const auto scope = cymbalHitFifo.read(1);
    if (scope.blockSize1 <= 0) return false;
    e = cymbalHitBuffer[(size_t) scope.startIndex1];
    return true;
}

void TympanisProcessor::setSelectedKitCymbal(int k) noexcept
{
    if (k >= 0 && k < kNumKitCymbals && cymbals[(size_t) k].preset.load() >= 0) uiCymbal.store(k);
}

void TympanisProcessor::keepSelectedKitCymbal() noexcept
{
    if (cymbals[(size_t) uiCymbal.load()].preset.load() >= 0) return;
    for (int k = 0; k < kNumKitCymbals; ++k)
        if (cymbals[(size_t) k].preset.load() >= 0)
        {
            uiCymbal.store(k);
            return;
        }
}

juce::AudioProcessorEditor* TympanisProcessor::createEditor()
{
    return new TympanisEditor(*this);
}

juce::RangedAudioParameter* TympanisProcessor::parameter(const juce::String& id) const
{
    if (auto* p = drumSettings.find(id)) return p;
    return params.getParameter(id);
}

std::atomic<float>* TympanisProcessor::parameterRaw(const juce::String& id) const
{
    if (auto* r = drumSettings.raw(id)) return r;
    return params.getRawParameterValue(id);
}

static juce::String poseText(const Pose& p)
{
    juce::StringArray a;
    for (double v : { p.x, p.y, p.z, p.forward, p.sideways, p.turn }) a.add(juce::String(v, 3));
    if (p.size != 1.0) a.add(juce::String(p.size, 3)); // its drawn size, when not its true size (a 7th value)
    return a.joinIntoString(" ");
}

static Pose poseFrom(const juce::var& v, bool cymbal = false)
{
    Pose p;
    const auto t = juce::StringArray::fromTokens(v.toString(), " ", "");
    if (t.size() != 6 && t.size() != 7) return p;
    p.placed = true;
    double* f[] = { &p.x, &p.y, &p.z, &p.forward, &p.sideways, &p.turn, &p.size };
    for (int i = 0; i < t.size(); ++i) *f[i] = t[i].getDoubleValue();
    return inKitArea(p, cymbal); // a session or kit file from before the kit area (or edited by hand): inside it
}

void TympanisProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = stateTree().createXml()) copyXmlToBinary(*xml, destData);
}

juce::ValueTree TympanisProcessor::stateTree() const
{
    auto state = const_cast<juce::AudioProcessorValueTreeState&>(params).copyState();
    // the drums' settings beside the host parameters, as they were saved when they were host
    // parameters (a PARAM per setting: its id and value), so sessions read the same either way
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d)   // slot by slot, so a session saved again is the same
        if (slotActive[d])
            for (auto* s : drumSettings.all())
                if (s->getParameterID().startsWith(juce::String(slots[d].key) + "_"))
                {
                    juce::ValueTree ps("PARAM");
                    ps.setProperty("id", s->getParameterID(), nullptr);
                    // its value as the audio thread has it, as the host's state saved a parameter's (so a
                    // session restored compares equal and leaves it as it was, on every platform's maths)
                    const auto* raw = drumSettings.raw(s->getParameterID());
                    ps.setProperty("value", raw != nullptr ? raw->load() : s->convertFrom0to1(s->getValue()), nullptr);
                    state.appendChild(ps, nullptr);
                }
    juce::ValueTree root("ModalisState");
    root.setProperty("version", kStateVersion, nullptr);
    root.appendChild(state, nullptr);
    {
        // the kit's drums (the kit builder): each slot's index, key, type and name, and its rows'
        // default notes (head, rim shot, side stick; -1 none)
        juce::ValueTree drums("Drums");
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
            if (slotActive[d])
            {
                juce::ValueTree t("Drum");
                t.setProperty("slot", (int) d, nullptr);
                t.setProperty("key", juce::String(slotKey[d]), nullptr);
                t.setProperty("type", juce::String(slotType[d]), nullptr);
                t.setProperty("name", juce::String(slotName[d]), nullptr);
                juce::StringArray dn;
                for (int a = 0; a < kArtsPerDrum; ++a) dn.add(juce::String(slotDefaultNotes[d * kArtsPerDrum + (size_t) a]));
                t.setProperty("default_notes", dn.joinIntoString(" "), nullptr);
                if (drumPoses[d].placed) t.setProperty("pose", poseText(drumPoses[d]), nullptr);
                drums.appendChild(t, nullptr);
            }
        root.appendChild(drums, nullptr);
    }
    juce::ValueTree map("MidiMap");
    map.setProperty("channel", midiChannel.load(), nullptr);
    for (size_t r = 0; r < rowsNow.size(); ++r) map.setProperty(rowsNow[r].id, rowNote(r).load(), nullptr);
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d]) map.setProperty(juce::String("ch_") + slots[d].key, drumChannels[d].load(), nullptr);
    map.setProperty("name", mapNameNow, nullptr);
    map.setProperty("file", mapFileNow.getFullPathName(), nullptr);
    map.setProperty("base", mapBase, nullptr);
    root.appendChild(map, nullptr);
    {
        // the velocity maps: a drum's only when it is not standard; "x:y x:y ..." per curve
        juce::ValueTree maps("VelocityMaps");
        const auto text = [](const std::vector<VelPoint>& pts) {
            juce::StringArray a;
            for (const auto& q : pts) a.add(juce::String(q.x, 0) + ":" + juce::String(q.y, 6));
            return a.joinIntoString(" ");
        };
        const juce::ScopedLock sl(velMapLock);
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
            if (! velMaps[d].isStandard())
            {
                juce::ValueTree m("Drum");
                m.setProperty("key", slots[d].key, nullptr);
                m.setProperty("strength", text(velMaps[d].strength), nullptr);
                m.setProperty("strike", text(velMaps[d].strike), nullptr);
                m.setProperty("rim_from", velMaps[d].rimFrom, nullptr);
                maps.appendChild(m, nullptr);
            }
        root.appendChild(maps, nullptr);
    }
    writeKitCymbals(root);
    juce::ValueTree ui("Editor");
    ui.setProperty("page", uiPage.load(), nullptr);
    ui.setProperty("drum", slots[(size_t) uiDrum.load()].key, nullptr);
    ui.setProperty("cymbal", kKitCymbals[(size_t) uiCymbal.load()].key, nullptr);
    // "natural" is Antique Maple (the name before 2026-11-28); "brown_fade" Brown Fade
    ui.setProperty("finish", uiFinish.load() == 3 ? "violet_shade" : uiFinish.load() == 2 ? "brown_fade" : uiFinish.load() == 1 ? "natural" : "green", nullptr);
    ui.setProperty("width", editorWidth.load(), nullptr);
    ui.setProperty("height", editorHeight.load(), nullptr);
    root.appendChild(ui, nullptr);
    return root;
}

void TympanisProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml(*xml);
    if (! root.hasType("ModalisState")) return;
    applyStateTree(root);
}

void TympanisProcessor::applyStateTree(const juce::ValueTree& root)
{
    const std::lock_guard<std::recursive_mutex> editLock(structureLock);   // the audio thread waits out the edit (silent blocks)
    drumPoses.fill({});
    cymbalPoses.fill({});
    hatPedalPoses.fill({});
    // the kit's drums first (their settings, rows and maps are read by their keys): as saved, or the
    // default kit (a session from before the kit builder)
    if (const auto drums = root.getChildWithName("Drums"); drums.isValid() && drums.getNumChildren() > 0)
    {
        defaultSlots();
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d)
            if (slotActive[d])
            {
                drumSettings.forget(juce::String(slots[d].key) + "_");
                slotActive[d] = false;
            }
        for (const auto t : drums)
        {
            const int d = (int) t.getProperty("slot", -1);
            const DrumInfo* type = findDrumType(t.getProperty("type").toString().toStdString());
            if (d < 0 || d >= kMaxDrums || type == nullptr || slotActive[(size_t) d]) continue;
            const juce::String key = t.getProperty("key", juce::String(type->key)).toString();
            setSlot((size_t) d, *type, key, t.getProperty("name", juce::String(type->name)).toString());
            drumPoses[(size_t) d] = poseFrom(t.getProperty("pose"));
            const auto dn = juce::StringArray::fromTokens(t.getProperty("default_notes", "").toString(), " ", "");
            for (int a = 0; a < kArtsPerDrum; ++a)
            {
                const int n = a < dn.size() ? dn[a].getIntValue() : kNoteNone;
                slotDefaultNotes[(size_t) (d * kArtsPerDrum + a)] = n;
                slotNotes[(size_t) (d * kArtsPerDrum + a)].store(n);
            }
        }
    }
    else
        defaultSlots();
    rebuildKit();
    auto state = root.getChildWithName(params.state.getType()).createCopy();
    // the velocity maps: standard unless saved; a session from before them with Rim Shots by
    // Velocity on (a parameter until 2026-12-06) opens with the rim shot from 120, as it played
    std::array<VelocityMap, kMaxDrums> maps {};
    if (state.isValid())
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
            if (auto ps = state.getChildWithProperty("id", pid(d, "rim_by_vel")); ps.isValid())
            {
                if (rimRow((int) d) >= 0 && (float) ps.getProperty("value") >= 0.5f) maps[d].rimFrom = kRimFromVelocity;
                state.removeChild(ps, nullptr);
            }
    if (const auto saved = root.getChildWithName("VelocityMaps"); saved.isValid())
    {
        const auto points = [](const juce::String& t) {
            std::vector<VelPoint> pts;
            for (const auto& tok : juce::StringArray::fromTokens(t, " ", ""))
                if (tok.containsChar(':'))
                    pts.push_back({ tok.upToFirstOccurrenceOf(":", false, false).getFloatValue(),
                                    tok.fromFirstOccurrenceOf(":", false, false).getFloatValue() });
            return pts;
        };
        for (const auto m : saved)
            for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
                if (m.hasType("Drum") && m.getProperty("key").toString() == slots[d].key)
                {
                    maps[d].strength = points(m.getProperty("strength").toString());
                    maps[d].strike = points(m.getProperty("strike").toString());
                    maps[d].rimFrom = (int) m.getProperty("rim_from", 0);
                }
    }
    for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
        setVelocityMap((int) d, maps[d]);
    if (state.isValid())
    {
        // a session from before the bass drums' Size switch (Kris, 2026-12-06) saved their unused depth (18):
        // 22", as they sounded
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
            if (! slots[d].strikePos)
                if (auto ps = state.getChildWithProperty("id", pid(d, "size")); ps.isValid() && (float) ps.getProperty("value") > 1.0f)
                    ps.setProperty("value", 0.0f, nullptr);
        // the drums' settings (saved as host parameters were): each by its id, its default when the
        // session has none
        for (auto* st : drumSettings.all())
        {
            const auto ps = state.getChildWithProperty("id", st->getParameterID());
            const float v = ps.isValid() ? (float) ps.getProperty("value") : st->convertFrom0to1(st->getDefaultValue());
            // as AudioProcessorValueTreeState restored a host parameter: only a value that differs
            if (auto* raw = drumSettings.raw(st->getParameterID()); raw == nullptr || ! juce::approximatelyEqual(v, raw->load()))
            {
                st->setValueNotifyingHost(st->convertTo0to1(v));
                if (raw != nullptr) raw->store(v);   // exactly as saved, so a session saved again is the same
            }
        }
        // the host's state holds its own two only (so a session saved again has each setting once)
        for (int i = state.getNumChildren(); --i >= 0;)
            if (drumSettings.find(state.getChild(i).getProperty("id").toString()) != nullptr)
                state.removeChild(i, nullptr);
        params.replaceState(state);
    }
    const auto map = root.getChildWithName("MidiMap");
    if (map.isValid())
    {
        // a session from before the drums' own channels: every drum on the saved channel
        const int all = juce::jlimit(1, 16, (int) map.getProperty("channel", kDefaultMidiChannel));
        midiChannel.store(all);
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
            drumChannels[d].store(juce::jlimit(1, 16, (int) map.getProperty(juce::String("ch_") + slots[d].key, all)));
        for (size_t r = 0; r < rowsNow.size(); ++r)
        {
            const int note = (int) map.getProperty(rowsNow[r].id, rowsNow[r].defaultNote);
            rowNote(r).store(note < 0 ? kNoteNone : juce::jlimit(0, 127, note));
        }
        // the first row (in row order) keeps a note that several saved rows share on a channel
        for (size_t r = 0; r < rowsNow.size(); ++r) clearClashes((int) r);
        mapNameNow = map.getProperty("name", "General MIDI").toString();
        const juce::String path = map.getProperty("file", "").toString();
        mapFileNow = path.isNotEmpty() && juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File();
        mapBase = map.hasProperty("base") ? map.getProperty("base").toString() : generalMidiJson();
    }
    // the kit cymbals (a session from before them: the default kit cymbals), then the note rule over
    // the drum rows
    readKitCymbals(root);
    for (size_t r = 0; r < rowsNow.size(); ++r) clearClashes((int) r);
    // a session from before the kit cymbals were in the maps: the map as loaded or saved gets the
    // kit cymbals' MIDI as they open
    mapBase = upgradedMapBase(mapBase);
    const auto ui = root.getChildWithName("Editor");
    // the selected kit cymbal: a session from before it (or without one) opens on kit cymbal 1
    uiCymbal.store(0);
    if (ui.isValid())
    {
        setEditorPage((int) ui.getProperty("page", 1));    // a session without one opens on KIT
        const juce::String key = ui.getProperty("drum", "").toString();
        for (size_t d = 0; d < (size_t) kMaxDrums; ++d) if (slotActive[d])
            if (key == slots[d].key) setSelectedDrum((int) d);
        const juce::String cymbalKey = ui.getProperty("cymbal", "").toString();
        for (size_t k = 0; k < kKitCymbals.size(); ++k)
            if (cymbalKey == kKitCymbals[k].key) uiCymbal.store((int) k);
        {
            const auto f = ui.getProperty("finish", "green").toString();
            setDrumFinish(f == "violet_shade" ? 3 : f == "brown_fade" ? 2 : f == "natural" ? 1 : 0);
        }
        const int w = (int) ui.getProperty("width", 0), h = (int) ui.getProperty("height", 0);
        if (w > 0 && h > 0) setEditorSize(w, h);
    }
    keepSelectedKitCymbal();
}

// The kit cymbals in the session: a KitCymbals element beside the drums' MidiMap, with a Cymbal
// element per kit cymbal: its key, on, then its settings exactly as Cymbalis saves its own on its
// session's Session element (cymbalis::session::toAttributes: preset, midiChannel, pedalCc, note_...,
// stick_..., chain_<id> when on, velmap_<id> when not standard; the tuning aside: each preset plays its bake's), the preset left out
// when the kit cymbal has none, then its five values under Cymbalis's parameter IDs.
void TympanisProcessor::writeKitCymbals(juce::ValueTree& root) const
{
    juce::ValueTree all("KitCymbals");
    for (size_t k = 0; k < cymbals.size(); ++k)
    {
        const auto& c = cymbals[k];
        juce::ValueTree t("Cymbal");
        t.setProperty("key", kKitCymbals[k].key, nullptr);
        t.setProperty("on", c.on.load() ? 1 : 0, nullptr);
        auto state = cymbalis::session::capture(*c.instrument, *c.noteMap);
        const int preset = c.preset.load();
        state.preset = std::max(0, preset);          // the kit cymbal's chosen preset, not the one its instrument parks on
        for (const auto& a : cymbalis::session::toAttributes(state))
            if (a.name != "preset" || preset >= 0)
                t.setProperty(juce::Identifier(a.name), juce::String(a.value), nullptr);
        for (size_t v = 0; v < kCymbalValues.size(); ++v) t.setProperty(kCymbalValues[v].key, c.values[v].load(), nullptr);
        if (cymbalPoses[k].placed) t.setProperty("pose", poseText(cymbalPoses[k]), nullptr);
        if (hatPedalPoses[k].placed) t.setProperty("pedal_pose", poseText(hatPedalPoses[k]), nullptr);
        all.appendChild(t, nullptr);
    }
    root.appendChild(all, nullptr);
}

// Back from the session. A session from before the kit cymbals, or a kit cymbal it lacks, takes the
// defaults. The settings are read by Cymbalis's own function (cymbalis::session::fromAttributes),
// with its fall-backs: a missing value takes its default; a former preset id (kFormerPresets) opens
// the preset in its place with the old id's notes and sticks; an unknown id opens the first preset,
// its sticks and chain switch passed over. They are set as cymbalis::session::apply sets them, the
// preset aside (the kit cymbal's own, which the audio thread hands to its instrument).
void TympanisProcessor::readKitCymbals(const juce::ValueTree& root)
{
    resetKitCymbals();
    const auto all = root.getChildWithName("KitCymbals");
    if (! all.isValid()) return;
    for (size_t k = 0; k < cymbals.size(); ++k)
    {
        const auto t = all.getChildWithProperty("key", kKitCymbals[k].key);
        if (! t.isValid() || ! t.hasType("Cymbal")) continue;
        cymbalPoses[k] = poseFrom(t.getProperty("pose"), true);
        hatPedalPoses[k] = poseFrom(t.getProperty("pedal_pose"));
        auto& c = cymbals[k];
        auto& nm = *c.noteMap;
        cymbalis::SessionAttributes a;
        for (int i = 0; i < t.getNumProperties(); ++i)
        {
            const auto name = t.getPropertyName(i);
            a.push_back({ name.toString().toStdString(), t.getProperty(name).toString().toStdString() });
        }
        const auto s = cymbalis::session::fromAttributes(a);
        nm.setMidiChannel(s.midiChannel);
        nm.setPedalCc(s.pedalCc);
        for (int r = 0; r < kCymbalRows; ++r) nm.setSlotNote(0, r, s.notes[(size_t) cymbalis::noteSet(0)][(size_t) r]);
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            if (cymbalis::kPresets[(size_t) p].ownNotes)
                for (int r = 0; r < kCymbalRows; ++r) nm.setSlotNote(p, r, s.notes[(size_t) cymbalis::noteSet(p)][(size_t) r]);
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            for (int r = 0; r < kCymbalRows; ++r)
                if (cymbalis::hasStickChoice(p, r))
                    nm.setSlotStick(p, r, s.sticks[(size_t) p][(size_t) r] == cymbalis::Stick::tip ? cymbalis::Stick::tip : cymbalis::Stick::shoulder);
        for (int p = 0; p < cymbalis::kNumPresets; ++p)
            if (c.instrument->presetHasChain(p)) c.instrument->setChainOn(p, s.chainOn[(size_t) p]);
        // each preset's VELOCITY MAP (velmap_<id>; none saved: the standard map), as cymbalis::session::apply sets them
        for (int p = 0; p < cymbalis::kNumPresets; ++p) c.instrument->setVelocityMap(p, s.velocityMaps[(size_t) p]);
        setKitCymbalPreset((int) k, t.hasProperty("preset") ? s.preset : -1);
        for (size_t v = 0; v < kCymbalValues.size(); ++v)
            setKitCymbalValue((int) k, (CymbalValue) v, (float) t.getProperty(kCymbalValues[v].key, kCymbalValues[v].def));
        c.on.store((int) t.getProperty("on", kKitCymbals[k].on ? 1 : 0) != 0);
    }
    // Only what is seen plays (Kris, 2026-12-14): a kit cymbal on with no place on the KIT page (a session or kit
    // file from before, the default kit's 20" PAPER-THIN, 22" SWISH and 22" RAVEN in it) is off; its preset and
    // notes are kept for + ADD.
    for (size_t k = 0; k < cymbals.size(); ++k)
        if (! cymbalPoses[k].placed && ! kitCymbalHasDefaultPlace((int) k)) cymbals[k].on.store(false);
}

VelocityMap TympanisProcessor::getVelocityMap(int drum) const
{
    const juce::ScopedLock sl(velMapLock);
    return velMaps[(size_t) juce::jlimit(0, kMaxDrums - 1, drum)];
}

void TympanisProcessor::setVelocityMap(int drum, VelocityMap m)
{
    if (drum < 0 || drum >= kMaxDrums) return;
    const auto d = (size_t) drum;
    m.sanitise();
    if (! slots[d].strikePos) m.strike = VelocityMap {}.strike;   // the bass drums: no Strike Position
    if (rimRow(drum) < 0) m.rimFrom = 0;                          // no rim shot to play
    auto& t = velTables[d];
    for (int v = 1; v <= 127; ++v)
    {
        // as MidiMessage::getFloatVelocity scales: a curve at velocity 100 plays exactly as a note at 100
        t.strength[(size_t) v].store(juce::jlimit(1.0f, 127.0f, evalVelCurve(m.strength, (float) v)) * (1.0f / 127.0f));
        t.strike[(size_t) v].store(evalVelCurve(m.strike, (float) v));
    }
    t.strengthOn.store(! m.strengthIsStandard());
    t.strikeOn.store(! m.strikeIsFlat());
    t.rimFrom.store(m.rimFrom);
    {
        const juce::ScopedLock sl(velMapLock);
        velMaps[d] = std::move(m);
    }
    ++velMapVersion;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TympanisProcessor(); }

// ---- Poses and the kit file (the kit builder)

void TympanisProcessor::setDrumPose(int d, const Pose& pose)
{
    const Pose p = pose.placed ? inKitArea(pose) : pose; // never out of the kit area (KitMap.h)
    if (! drumActive(d) || drumPoses[(size_t) d] == p) return;
    drumPoses[(size_t) d] = p;
    kitVersionNow.fetch_add(1);
}

void TympanisProcessor::setHatPedalPose(int k, const Pose& pose)
{
    const Pose p = pose.placed ? inKitArea(pose) : pose;
    if (k < 0 || k >= kNumKitCymbals || hatPedalPoses[(size_t) k] == p) return;
    hatPedalPoses[(size_t) k] = p;
    kitVersionNow.fetch_add(1);
}

void TympanisProcessor::setKitCymbalPose(int k, const Pose& pose)
{
    const Pose p = pose.placed ? inKitArea(pose, true) : pose; // a cymbal: the back edge as ABOVE draws it
    if (k < 0 || k >= kNumKitCymbals || cymbalPoses[(size_t) k] == p) return;
    cymbalPoses[(size_t) k] = p;
    kitVersionNow.fetch_add(1);
}

namespace
{
// A ValueTree as JSON and back: {"node": its type, its properties ..., "children": [...]}.
juce::var treeToVar(const juce::ValueTree& t)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("node", t.getType().toString());
    for (int i = 0; i < t.getNumProperties(); ++i)
        o->setProperty(t.getPropertyName(i), t.getProperty(t.getPropertyName(i)));
    if (t.getNumChildren() > 0)
    {
        juce::Array<juce::var> ch;
        for (const auto c : t) ch.add(treeToVar(c));
        o->setProperty("children", ch);
    }
    return juce::var(o);
}

juce::ValueTree varToTree(const juce::var& v)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr || ! o->hasProperty("node")) return {};
    juce::ValueTree t(juce::Identifier(o->getProperty("node").toString()));
    for (const auto& p : o->getProperties())
        if (p.name.toString() != "node" && p.name.toString() != "children")
            t.setProperty(p.name, p.value, nullptr);
    if (const auto* ch = o->getProperty("children").getArray())
        for (const auto& c : *ch)
            if (auto ct = varToTree(c); ct.isValid()) t.appendChild(ct, nullptr);
    return t;
}

constexpr const char* kKitParts[] { "Drums", "MidiMap", "VelocityMaps", "KitCymbals" };
}

juce::String TympanisProcessor::kitFileJson() const
{
    const auto root = stateTree();
    juce::ValueTree kit("ModalisKit");
    kit.setProperty("version", 1, nullptr);
    // the drums' settings and the Snare Buzz (not the Main Volume)
    juce::ValueTree settings("Settings");
    if (const auto st = root.getChildWithName(params.state.getType()); st.isValid())
        for (const auto ps : st)
            if (ps.getProperty("id").toString() != "main_volume")
                settings.appendChild(ps.createCopy(), nullptr);
    kit.appendChild(settings, nullptr);
    for (const char* part : kKitParts)
        if (auto t = root.getChildWithName(part).createCopy(); t.isValid())
        {
            if (t.hasType("MidiMap")) t.removeProperty("file", nullptr);
            kit.appendChild(t, nullptr);
        }
    if (const auto ui = root.getChildWithName("Editor"); ui.isValid())
        kit.setProperty("finish", ui.getProperty("finish"), nullptr);
    auto* o = new juce::DynamicObject();
    o->setProperty("format", "Modalis kit");
    o->setProperty("version", 1);
    o->setProperty("kit", treeToVar(kit));
    return juce::JSON::toString(juce::var(o));
}

bool TympanisProcessor::loadKitJson(const juce::String& json)
{
    const auto v = juce::JSON::parse(json);
    if (v.getProperty("format", "").toString() != "Modalis kit") return false;
    const auto kit = varToTree(v.getProperty("kit", {}));
    if (! kit.hasType("ModalisKit")) return false;
    auto root = stateTree();
    for (const char* part : kKitParts)
    {
        if (auto old = root.getChildWithName(part); old.isValid()) root.removeChild(old, nullptr);
        if (auto t = kit.getChildWithName(part); t.isValid()) root.appendChild(t.createCopy(), nullptr);
    }
    // the kit's settings in place of the session's (the Main Volume kept)
    auto st = root.getChildWithName(params.state.getType());
    if (st.isValid())
    {
        for (int i = st.getNumChildren(); --i >= 0;)
            if (st.getChild(i).getProperty("id").toString() != "main_volume") st.removeChild(i, nullptr);
        for (const auto ps : kit.getChildWithName("Settings"))
            if (ps.getProperty("id").toString() != "main_volume") st.appendChild(ps.createCopy(), nullptr);
    }
    if (auto ui = root.getChildWithName("Editor"); ui.isValid() && kit.hasProperty("finish"))
        ui.setProperty("finish", kit.getProperty("finish"), nullptr);
    applyStateTree(root);
    return true;
}

bool TympanisProcessor::saveKitFile(const juce::File& f) const
{
    return f.replaceWithText(kitFileJson());
}

bool TympanisProcessor::loadKitFile(const juce::File& f)
{
    return f.existsAsFile() && loadKitJson(f.loadFileAsString());
}
