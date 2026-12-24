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
            1.1005, 1.0924, 1.0825, 1.0703, 1.0558, 1.0361, 1, 0.98561, 0.95474, 0.92083, 0.88271, 0.84197, 0.79579, 0.75173, 0.70244, 0.65667, 0.62745,
            1.0903, 1.082, 1.0721, 1.0603, 1.0466, 1.0289, 1, 0.95738, 0.90119, 0.84757, 0.79715, 0.75038, 0.70729, 0.6664, 0.63003, 0.59717, 0.56819,
            1.083, 1.0754, 1.0663, 1.0554, 1.0429, 1.0266, 1, 0.97475, 0.9366, 0.89678, 0.85584, 0.81579, 0.77634, 0.7374, 0.70059, 0.66603, 0.63549,
            1.0739, 1.0673, 1.0594, 1.0499, 1.039, 1.0245, 1, 0.9155, 0.8306, 0.75365, 0.68493, 0.62525, 0.57257, 0.52573, 0.48404, 0.44763, 0.41613,
            1.074, 1.0666, 1.058, 1.0479, 1.0365, 1.0222, 1, 0.88619, 0.78076, 0.69283, 0.61971, 0.55827, 0.5068, 0.46291, 0.42478, 0.39246, 0.36517,
            1.0859, 1.0778, 1.0682, 1.0568, 1.0436, 1.0266, 1, 0.83151, 0.6929, 0.58575, 0.50134, 0.43472, 0.37955, 0.33385, 0.29681, 0.26121, 0.23887,
            1.0954, 1.0866, 1.0762, 1.0638, 1.0495, 1.0309, 1, 0.80887, 0.65804, 0.54882, 0.46468, 0.40189, 0.35084, 0.31, 0.27228, 0.24218, 0.2221,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.1285, 1.1182, 1.1056, 1.0902, 1.0717, 1.0467, 1, 0.91799, 0.80414, 0.69825, 0.60281, 0.52502, 0.45456, 0.3986, 0.34987, 0.31038, 0.28028,
            1.1306, 1.1164, 1.1004, 1.0823, 1.0625, 1.0381, 1, 1.0301, 1.031, 1.0276, 1.019, 1.0056, 0.98864, 0.96338, 0.93768, 0.88968, 0.87008,
            1.1219, 1.1089, 1.0939, 1.0768, 1.0578, 1.0345, 1, 1.0116, 1.0001, 0.98615, 0.95922, 0.92819, 0.89202, 0.85253, 0.8061, 0.7599, 0.71733,
            1.1258, 1.1116, 1.0955, 1.0771, 1.0569, 1.0327, 1, 1.0134, 1.0033, 0.98534, 0.96427, 0.93459, 0.90022, 0.86121, 0.82108, 0.77877, 0.73812,
            1.1853, 1.1639, 1.1395, 1.1119, 1.0821, 1.0472, 1, 1.0336, 1.0294, 1.0209, 0.99459, 0.96818, 0.93182, 0.88515, 0.83764, 0.78951, 0.73852,
            1.1558, 1.1382, 1.1179, 1.0948, 1.0695, 1.0394, 1, 1.0159, 1.0083, 0.99453, 0.97657, 0.95754, 0.93584, 0.90752, 0.87866, 0.84442, 0.80954,
            1.1324, 1.1179, 1.1012, 1.082, 1.0608, 1.035, 1, 1.0093, 0.98611, 0.95216, 0.90918, 0.85995, 0.81173, 0.76006, 0.70975, 0.66278, 0.61814,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.1757, 1.1592, 1.1401, 1.118, 1.0924, 1.0589, 1, 1.0777, 1.1124, 1.1143, 1.1062, 1.1516, 1.1527, 1.2225, 1.2298, 1.2504, 1.2893,
            1.2035, 1.1801, 1.1538, 1.124, 1.0914, 1.0519, 1, 1.1314, 1.1741, 1.1977, 1.208, 1.2288, 1.259, 1.2852, 1.3016, 1.3238, 1.343,
            1.163, 1.144, 1.1226, 1.0985, 1.0719, 1.0399, 1, 1.0626, 1.101, 1.1216, 1.1314, 1.1422, 1.1617, 1.1947, 1.2085, 1.2259, 1.231,
            1.2593, 1.2329, 1.2034, 1.1701, 1.1329, 1.0852, 1, 1.0797, 1.1225, 1.1556, 1.1971, 1.2448, 1.2992, 1.3547, 1.4226, 1.4792, 1.5416,
            1.2046, 1.179, 1.1509, 1.1198, 1.0866, 1.0478, 1, 1.0518, 1.0712, 1.0647, 1.0934, 1.1073, 1.1426, 1.1717, 1.1851, 1.2072, 1.2489,
            1.1433, 1.1266, 1.108, 1.0869, 1.0638, 1.0358, 1, 1.1182, 1.104, 1.0867, 1.1014, 1.14, 1.1536, 1.1552, 1.1412, 1.1529, 1.1873,
            1.1828, 1.1616, 1.1378, 1.111, 1.0817, 1.0463, 1, 1.0933, 1.125, 1.1332, 1.1365, 1.144, 1.1557, 1.1642, 1.179, 1.2016, 1.2234,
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
            1, 1.0898, 1.1726, 1.2449, 1.4271, 1.7134, 2.0855, 2.3535, 2.5665, 2.4037, 1.9504,
            1, 1.0839, 1.1634, 1.2109, 1.3333, 1.6105, 1.8344, 2.0933, 2.1902, 2.1396, 1.6967,
            1, 1.0826, 1.138, 1.2235, 1.2719, 1.5251, 1.8574, 1.9844, 2.1219, 2.054, 1.7053,
            1, 1.0653, 1.1211, 1.1137, 1.2421, 1.6065, 1.9189, 2.1393, 2.5215, 2.4083, 1.7904,
            1, 1.069, 1.0932, 1.1085, 1.2191, 1.4864, 1.5676, 1.9557, 2.2195, 2.0222, 1.4954,
            1, 1.0632, 1.1196, 1.0972, 1.2085, 1.361, 1.5373, 1.9608, 2.1615, 1.8584, 1.469,
            1, 1.1089, 1.2271, 1.1782, 1.2343, 1.4189, 1.6167, 1.8075, 1.947, 2.0857, 1.5781,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.1065, 1.2293, 1.3451, 1.6104, 1.8644, 1.9932, 2.3069, 2.3744, 2.1011, 2.1086,
            1, 1.1077, 1.2555, 1.3657, 1.5414, 1.8601, 2.0365, 2.1808, 2.4452, 2.2363, 1.9834,
            1, 1.1044, 1.2158, 1.316, 1.4851, 1.8036, 2.0084, 2.2196, 2.3576, 2.2489, 1.985,
            1, 1.1039, 1.1807, 1.3284, 1.4668, 1.8005, 2.0364, 2.1961, 2.3356, 2.1708, 1.8751,
            1, 1.098, 1.2812, 1.4303, 1.6624, 1.972, 1.977, 2.0297, 2.2724, 2.2709, 2.1353,
            1, 1.1096, 1.2659, 1.503, 1.7475, 2.0568, 2.2501, 2.1966, 2.3533, 2.3641, 2.2035,
            1, 1.1232, 1.2959, 1.4694, 1.7204, 2.0544, 2.3691, 2.4077, 2.5817, 2.4229, 2.5084,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0662, 1.1674, 1.1544, 1.3729, 1.4619, 1.612, 1.6052, 1.5924, 1.5204, 1.4223,
            1, 1.076, 1.163, 1.2153, 1.3839, 1.4971, 1.6841, 1.7407, 1.7338, 1.5865, 1.5882,
            1, 1.0666, 1.137, 1.0923, 1.2297, 1.454, 1.5429, 1.6198, 1.9249, 1.8511, 1.5751,
            1, 1.0359, 0.99608, 0.98297, 1.0624, 1.0823, 1.1979, 1.3644, 1.3697, 1.2785, 1.0995,
            1, 1.021, 1.071, 0.95658, 0.8665, 0.89138, 1.0031, 1.1072, 1.2277, 1.1498, 1.0112,
            1, 0.99284, 0.80797, 0.69248, 0.55606, 0.62388, 0.56439, 0.60109, 0.7856, 0.80518, 0.80307,
            1, 1.06, 1.101, 0.99288, 0.75774, 0.6262, 0.52837, 0.50146, 0.62357, 0.78495, 1.4033,
        },
        } };
        w.k = k;
        // the level (copper_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0663, 1.0581, 1.0491, 1.0393, 1.0286, 1.0167, 1, 0.97739, 0.95449, 0.93148, 0.90699, 0.86949, 0.8327, 0.81596, 0.80318, 0.81434, 0.83985,
            1.0637, 1.0557, 1.047, 1.0375, 1.0271, 1.0157, 1, 0.97949, 0.95479, 0.93286, 0.90754, 0.86965, 0.84067, 0.81699, 0.80628, 0.80883, 0.8351,
            1.0708, 1.0617, 1.0518, 1.0411, 1.0297, 1.0172, 1, 0.97888, 0.95148, 0.92456, 0.89853, 0.85483, 0.81384, 0.79732, 0.78221, 0.78529, 0.81268,
            1.0862, 1.0738, 1.0607, 1.0471, 1.033, 1.0184, 1, 0.97666, 0.93358, 0.90921, 0.87443, 0.80812, 0.764, 0.73498, 0.707, 0.72698, 0.78566,
            1.1112, 1.0939, 1.0759, 1.0576, 1.0394, 1.0211, 1, 0.96826, 0.92643, 0.89187, 0.84041, 0.76558, 0.72919, 0.67165, 0.63753, 0.66558, 0.73937,
            1.124, 1.1052, 1.0857, 1.0656, 1.0453, 1.0245, 1, 0.96987, 0.9207, 0.89311, 0.84139, 0.78207, 0.72995, 0.65557, 0.62866, 0.6767, 0.7451,
            1.1584, 1.1366, 1.1133, 1.0887, 1.0628, 1.0349, 1, 0.97388, 0.91001, 0.8961, 0.85797, 0.78854, 0.72625, 0.69127, 0.66929, 0.65853, 0.75993,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0915, 1.0789, 1.0651, 1.0501, 1.0341, 1.0168, 1, 0.9844, 0.94919, 0.91994, 0.87735, 0.82967, 0.80198, 0.77816, 0.77282, 0.79477, 0.80108,
            1.0804, 1.0696, 1.0576, 1.0446, 1.0306, 1.0155, 1, 0.98099, 0.94659, 0.92182, 0.89094, 0.84323, 0.81567, 0.8053, 0.78455, 0.79987, 0.82103,
            1.0721, 1.0627, 1.0524, 1.041, 1.0287, 1.0147, 1, 0.98137, 0.95427, 0.92898, 0.90195, 0.85867, 0.83016, 0.81682, 0.80514, 0.81226, 0.83321,
            1.0593, 1.0518, 1.0433, 1.034, 1.0237, 1.0122, 1, 0.98704, 0.96958, 0.95069, 0.93124, 0.89428, 0.86884, 0.85877, 0.8513, 0.85705, 0.87415,
            1.055, 1.0479, 1.04, 1.0314, 1.0219, 1.0115, 1, 0.99127, 0.97175, 0.95503, 0.93173, 0.89935, 0.88619, 0.88203, 0.87055, 0.8703, 0.88071,
            1.0552, 1.0479, 1.0399, 1.0312, 1.0219, 1.0109, 1, 0.99124, 0.97216, 0.95009, 0.92508, 0.89064, 0.86918, 0.87137, 0.86401, 0.86329, 0.87846,
            1.0581, 1.0503, 1.0413, 1.032, 1.022, 1.0113, 1, 0.98887, 0.96596, 0.94509, 0.9176, 0.87898, 0.84855, 0.84744, 0.83786, 0.84915, 0.85051,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0571, 1.0475, 1.0375, 1.0275, 1.0179, 1.0087, 1, 0.99926, 0.94849, 0.9287, 0.86685, 0.82839, 0.77451, 0.77364, 0.77952, 0.7885, 0.80651,
            1.0594, 1.049, 1.0383, 1.0278, 1.0176, 1.0082, 1, 1.0001, 0.95245, 0.91614, 0.86198, 0.81169, 0.757, 0.75918, 0.72983, 0.75803, 0.77085,
            1.0598, 1.0489, 1.0378, 1.0269, 1.0166, 1.0073, 1, 0.99871, 0.95251, 0.93162, 0.88717, 0.81656, 0.77823, 0.75493, 0.71694, 0.70582, 0.76277,
            1.0617, 1.0505, 1.0392, 1.0279, 1.0173, 1.0075, 1, 1.0148, 0.99653, 0.97627, 0.92265, 0.88897, 0.84908, 0.81782, 0.79691, 0.83861, 0.86753,
            1.0709, 1.0582, 1.0453, 1.0325, 1.0203, 1.009, 1, 1.0212, 0.97603, 0.98633, 0.98674, 0.95007, 0.90116, 0.86612, 0.84444, 0.86375, 0.91116,
            1.073, 1.0597, 1.0463, 1.033, 1.0205, 1.009, 1, 1.0137, 1.0213, 1.0183, 1.0155, 0.97862, 0.95915, 0.95352, 0.90658, 0.9176, 0.95545,
            1.0683, 1.0558, 1.0431, 1.0307, 1.0189, 1.0083, 1, 0.99416, 0.93974, 0.89206, 0.86244, 0.85998, 0.88671, 0.91192, 0.88244, 0.92151, 0.92524,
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
            1, 1.0783, 1.2557, 1.4964, 1.898, 2.3813, 2.8016, 2.8501, 2.8723, 2.9518, 3.1049,
            1, 1.0753, 1.1805, 1.3151, 1.7437, 2.2081, 2.4147, 2.2433, 2.0618, 1.9643, 2.0582,
            1, 1.0615, 1.1462, 1.273, 1.535, 2.0791, 2.2125, 2.2199, 2.2137, 1.932, 1.8705,
            1, 1.0406, 1.0962, 1.254, 1.6188, 1.9482, 2.1269, 2.3808, 2.1624, 2.0363, 2.0892,
            1, 1.0551, 1.092, 1.2508, 1.5435, 1.8608, 2.1076, 2.3233, 2.1031, 2.0615, 2.0084,
            1, 1.0118, 1.0584, 1.0609, 1.328, 1.722, 2.1236, 2.2633, 2.0571, 1.7604, 1.8535,
            1, 1.0106, 1.0176, 1.0651, 1.1185, 1.5077, 1.7432, 1.8713, 1.6355, 1.3933, 1.1921,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0206, 1.0221, 1.1464, 1.2964, 1.484, 1.671, 1.7196, 1.6666, 1.52, 1.7163,
            1, 1.0358, 1.0772, 1.1963, 1.4354, 1.6971, 1.8098, 1.8902, 1.7175, 1.6319, 1.6872,
            1, 1.0133, 1.0221, 1.0664, 1.2539, 1.5034, 1.6158, 1.6848, 1.5541, 1.525, 1.5691,
            1, 1.0412, 1.1345, 1.2483, 1.4241, 1.672, 1.9449, 1.771, 1.8343, 1.6039, 1.7861,
            1, 0.98053, 0.99141, 1.0332, 1.0905, 1.2485, 1.3512, 1.3897, 1.3388, 1.2908, 1.2693,
            1, 1.0136, 1.0573, 1.1401, 1.2292, 1.405, 1.5182, 1.5491, 1.5686, 1.4521, 1.5049,
            1, 1.0191, 1.0524, 1.0913, 1.1763, 1.3258, 1.453, 1.4633, 1.4861, 1.3868, 1.5374,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 0.96803, 0.92395, 0.89365, 0.90097, 0.94598, 0.92906, 0.85274, 0.74094, 0.61596, 0.55935,
            1, 0.95025, 0.90687, 0.86837, 0.88056, 0.90221, 0.96084, 0.90235, 0.75629, 0.67851, 0.61381,
            1, 0.92241, 0.83435, 0.80432, 0.74812, 0.72803, 0.78518, 0.78341, 0.67852, 0.57268, 0.48724,
            1, 0.938, 0.8962, 0.85596, 0.84229, 0.89898, 0.97404, 0.8816, 0.78262, 0.63882, 0.63305,
            1, 0.9441, 0.94243, 0.88803, 0.951, 0.92244, 0.93929, 0.93199, 0.78679, 0.62667, 0.62251,
            1, 0.93889, 0.87901, 0.82633, 0.83013, 0.80949, 0.75613, 0.72983, 0.67473, 0.56054, 0.44168,
            1, 0.95159, 0.90321, 0.92993, 0.81783, 0.92215, 0.88795, 0.81111, 0.74737, 0.64531, 0.59726,
        },
        } };
        w.k = k;
        // the level (sp_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0603, 1.0555, 1.0498, 1.0428, 1.0344, 1.0229, 1, 0.97246, 0.92285, 0.86901, 0.80398, 0.73321, 0.66859, 0.63037, 0.59882, 0.56675, 0.53072,
            1.0569, 1.0522, 1.0467, 1.0402, 1.0324, 1.0218, 1, 0.98408, 0.94681, 0.90796, 0.84629, 0.779, 0.73496, 0.70061, 0.69033, 0.6743, 0.64099,
            1.0513, 1.0478, 1.0434, 1.0378, 1.031, 1.0212, 1, 0.97621, 0.94168, 0.9059, 0.8629, 0.80283, 0.76709, 0.73973, 0.71528, 0.70137, 0.67624,
            1.0513, 1.0473, 1.0425, 1.0366, 1.0295, 1.0196, 1, 0.97745, 0.94387, 0.90503, 0.84925, 0.78456, 0.74212, 0.69944, 0.68667, 0.66732, 0.63496,
            1.0566, 1.0522, 1.047, 1.0406, 1.033, 1.0223, 1, 0.97323, 0.93959, 0.90054, 0.85074, 0.79602, 0.73669, 0.69667, 0.68829, 0.66628, 0.64023,
            1.0661, 1.0603, 1.0537, 1.046, 1.0371, 1.0251, 1, 1.001, 0.97542, 0.95389, 0.90235, 0.84367, 0.77222, 0.74359, 0.74816, 0.75385, 0.71086,
            1.0752, 1.0696, 1.0627, 1.0543, 1.0442, 1.0299, 1, 0.96906, 0.93149, 0.89241, 0.84827, 0.77271, 0.71816, 0.68007, 0.67256, 0.66638, 0.64033,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.086, 1.0778, 1.068, 1.0563, 1.0426, 1.0248, 1, 0.99025, 0.96066, 0.91679, 0.86836, 0.81981, 0.77229, 0.73544, 0.71077, 0.6897, 0.6529,
            1.0752, 1.0681, 1.0596, 1.0495, 1.0378, 1.0214, 1, 1.0151, 0.99417, 0.96367, 0.92724, 0.88211, 0.84538, 0.81356, 0.80106, 0.78622, 0.75931,
            1.0715, 1.0645, 1.0562, 1.0463, 1.0348, 1.0201, 1, 1.0233, 1.0117, 0.9866, 0.95243, 0.91077, 0.8667, 0.8318, 0.7992, 0.76429, 0.72726,
            1.0538, 1.0487, 1.0426, 1.0361, 1.0279, 1.0173, 1, 1.0186, 1.0062, 0.99181, 0.96627, 0.93482, 0.89637, 0.89519, 0.87286, 0.87827, 0.85467,
            1.0334, 1.0306, 1.0272, 1.023, 1.0179, 1.0113, 1, 1.0157, 1.0192, 1.017, 1.0094, 0.99324, 0.97642, 0.96187, 0.95182, 0.93848, 0.91803,
            1.0454, 1.0419, 1.0377, 1.0325, 1.0248, 1.0158, 1, 1.0032, 0.99459, 0.98222, 0.96665, 0.94371, 0.92254, 0.905, 0.89312, 0.88218, 0.86219,
            1.0466, 1.0432, 1.0388, 1.0334, 1.0267, 1.0174, 1, 0.98909, 0.96779, 0.94177, 0.90963, 0.87155, 0.83124, 0.79773, 0.76841, 0.7403, 0.70773,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0155, 1.0138, 1.0118, 1.0094, 1.0068, 1.0035, 1, 1.0093, 1.0065, 1.0019, 0.99801, 0.992, 0.99056, 0.98941, 0.99552, 1.0003, 1.0002,
            1.0197, 1.0175, 1.0149, 1.0119, 1.0085, 1.0044, 1, 1.0067, 1.0054, 1.0041, 0.99592, 0.98919, 0.98285, 0.98719, 0.997, 0.99972, 1.0002,
            1.0259, 1.0229, 1.0195, 1.0156, 1.0111, 1.0057, 1, 1.0141, 1.0194, 1.015, 1.0142, 1.0124, 1.0057, 0.99903, 1.0079, 1.0125, 1.0126,
            1.0226, 1.02, 1.0171, 1.0136, 1.0097, 1.005, 1, 1.0201, 1.0211, 1.019, 1.0139, 1.0056, 0.99719, 1.0037, 1.0095, 1.0136, 1.0119,
            1.0149, 1.0132, 1.0113, 1.009, 1.0065, 1.0033, 1, 1.0157, 1.0137, 1.0118, 1.0058, 1.005, 1.0039, 1.005, 1.0069, 1.0092, 1.008,
            1.0284, 1.0251, 1.0214, 1.0171, 1.0123, 1.0063, 1, 1.0251, 1.0232, 1.0179, 1.0116, 1.0081, 1.0072, 1.011, 1.0138, 1.019, 1.023,
            1.0307, 1.0272, 1.0232, 1.0185, 1.0132, 1.0068, 1, 1.0157, 1.0103, 0.98923, 0.99721, 0.97123, 0.96953, 0.97861, 0.98967, 1.0061, 1.0134,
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
            1, 1.1653, 1.3886, 1.6338, 2.011, 2.4502, 2.6005, 2.4387, 2.5339, 2.5876, 3.2028,
            1, 1.2071, 1.472, 1.7919, 2.0689, 2.7806, 2.8182, 2.5888, 2.7824, 2.943, 3.5558,
            1, 1.1616, 1.3766, 1.5719, 1.8965, 2.3352, 2.4656, 2.1717, 2.2426, 2.2133, 2.7942,
            1, 1.1862, 1.4382, 1.666, 2.0865, 2.7614, 2.9823, 3.2106, 3.1127, 3.1402, 3.8531,
            1, 1.1367, 1.3061, 1.5091, 1.6958, 2.1025, 2.3761, 2.0448, 1.9472, 2.118, 2.4514,
            1, 1.1197, 1.2262, 1.2363, 1.5945, 2.0305, 2.5728, 2.6663, 2.568, 2.8737, 3.5491,
            1, 1.0418, 1.0635, 1.1144, 1.0599, 1.0594, 1.1279, 1.2622, 1.3261, 1.2684, 1.5634,
        },
        // rim: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.1002, 1.1588, 1.2004, 1.3422, 1.54, 1.5564, 1.4388, 1.3783, 1.4071, 1.4702,
            1, 1.0416, 1.0878, 1.1046, 1.0882, 1.26, 1.2866, 1.1571, 1.0393, 1.0476, 1.1115,
            1, 1.1034, 1.2733, 1.3957, 1.5003, 1.9804, 1.9492, 1.7436, 1.7028, 1.7996, 1.9617,
            1, 1.0851, 1.2393, 1.3387, 1.5726, 1.6968, 2.0447, 1.7005, 1.4511, 1.6172, 1.7151,
            1, 1.0988, 1.173, 1.2532, 1.3777, 1.5943, 1.6735, 1.702, 1.56, 1.6192, 1.7976,
            1, 1.0954, 1.1766, 1.2573, 1.3663, 1.5742, 1.7796, 1.8863, 1.7364, 1.7635, 2.2671,
            1, 1.1166, 1.2096, 1.2604, 1.4248, 1.7339, 2.0441, 2.0938, 2.1813, 2.0703, 2.4292,
        },
        // side: velocity 1 .. 0 (rows), L 0 .. 1 (columns)
        {
            1, 1.0394, 1.0664, 1.0343, 1.1285, 1.1144, 1.195, 1.0845, 0.92298, 0.92516, 0.87482,
            1, 1.0342, 1.0143, 1.0436, 1.0946, 1.1107, 1.233, 1.1043, 0.96601, 0.99986, 0.93479,
            1, 1.0173, 1.0292, 0.97972, 0.9855, 0.99264, 1.1718, 1.0558, 0.94251, 0.98106, 0.82811,
            1, 1.011, 1.0248, 0.98171, 0.98807, 1.151, 1.1264, 1.0996, 0.86914, 0.8783, 0.94312,
            1, 1.0245, 1.0449, 1.0056, 1.0286, 1.1523, 1.2367, 1.1731, 1.1304, 0.97951, 0.99218,
            1, 0.99892, 0.98954, 0.94773, 0.96772, 1.0021, 0.93698, 0.88556, 0.85914, 0.86487, 0.72978,
            1, 1.04, 1.0506, 1.088, 1.1594, 1.1669, 1.0924, 1.048, 1.0169, 0.95869, 1.0599,
        },
        } };
        w.k = k;
        // the level (sp_v3.py table, V3): each hit's gain keeping its loudness at the default's (K-weighted, 0.4 s)
        w.lvlKnobs = { 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 };
        const std::array<std::vector<double>, kNumArts> lvl { {
        // head: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0512, 1.0487, 1.0453, 1.0406, 1.0342, 1.0242, 1, 0.95342, 0.90027, 0.84766, 0.78805, 0.72401, 0.67516, 0.64175, 0.60122, 0.55972, 0.50551,
            1.0487, 1.0452, 1.041, 1.0358, 1.0295, 1.0204, 1, 0.95072, 0.8955, 0.84103, 0.78892, 0.70952, 0.66856, 0.64809, 0.60954, 0.56756, 0.50956,
            1.0517, 1.0477, 1.0428, 1.0369, 1.0298, 1.0201, 1, 0.96284, 0.91603, 0.87294, 0.82277, 0.76057, 0.72094, 0.70898, 0.68, 0.65259, 0.59497,
            1.0508, 1.0471, 1.0425, 1.0369, 1.0301, 1.0204, 1, 0.96287, 0.91571, 0.87165, 0.8148, 0.74025, 0.69417, 0.65551, 0.62973, 0.59629, 0.53949,
            1.0691, 1.0618, 1.0537, 1.0448, 1.035, 1.0226, 1, 0.96144, 0.90887, 0.85993, 0.81279, 0.73775, 0.67954, 0.67639, 0.67081, 0.63376, 0.57641,
            1.0634, 1.0573, 1.0505, 1.0427, 1.0339, 1.0225, 1, 0.95448, 0.91231, 0.88659, 0.81932, 0.73677, 0.66462, 0.64333, 0.63381, 0.59092, 0.52252,
            1.07, 1.063, 1.0551, 1.0462, 1.0363, 1.0234, 1, 0.9813, 0.95605, 0.9303, 0.91229, 0.88109, 0.83753, 0.79976, 0.76381, 0.74246, 0.67855,
        },
        // rim: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.0965, 1.088, 1.0771, 1.064, 1.0484, 1.0281, 1, 0.97671, 0.95495, 0.93284, 0.90126, 0.8627, 0.84143, 0.82851, 0.8111, 0.78791, 0.76369,
            1.0731, 1.0663, 1.058, 1.0481, 1.036, 1.0201, 1, 0.99672, 0.97947, 0.96273, 0.94279, 0.90575, 0.88055, 0.87096, 0.85856, 0.83646, 0.80735,
            1.0692, 1.0631, 1.0557, 1.0465, 1.0356, 1.0209, 1, 0.99752, 0.98198, 0.96793, 0.94867, 0.91226, 0.89243, 0.88388, 0.86755, 0.84028, 0.80636,
            1.0559, 1.051, 1.0451, 1.0378, 1.0292, 1.0178, 1, 1.0054, 0.99192, 0.98254, 0.96493, 0.94737, 0.92366, 0.93528, 0.945, 0.93443, 0.91662,
            1.0675, 1.0618, 1.0546, 1.0451, 1.0347, 1.021, 1, 1.012, 1.0037, 0.99677, 0.98415, 0.96802, 0.9627, 0.96608, 0.97745, 0.97891, 0.9631,
            1.084, 1.0776, 1.0695, 1.0591, 1.0462, 1.0285, 1, 1.014, 1.0072, 0.99551, 0.98277, 0.96374, 0.94609, 0.93244, 0.92447, 0.9114, 0.89074,
            1.1199, 1.1119, 1.1008, 1.0861, 1.0672, 1.0409, 1, 0.96997, 0.93237, 0.89105, 0.84523, 0.79766, 0.75302, 0.71444, 0.67789, 0.64351, 0.60846,
        },
        // side: velocity 1 .. 0 (rows), knob 0, 0.025, 0.05, 0.075, 0.1, 0.125, 0.15, 0.235, 0.32, 0.405, 0.49, 0.575, 0.66, 0.745, 0.83, 0.915, 1 (columns)
        {
            1.015, 1.0133, 1.0114, 1.0091, 1.0065, 1.0034, 1, 1.006, 0.99757, 0.9951, 0.98171, 0.9727, 0.96528, 0.97364, 0.98531, 0.98264, 0.98308,
            1.0193, 1.0171, 1.0146, 1.0117, 1.0084, 1.0043, 1, 0.99915, 0.99591, 0.9882, 0.97985, 0.96695, 0.94879, 0.96503, 0.97868, 0.97373, 0.97517,
            1.0257, 1.0228, 1.0194, 1.0155, 1.0111, 1.0057, 1, 1.0035, 0.99864, 1.0015, 0.99333, 0.98693, 0.96324, 0.97892, 0.99084, 0.98459, 0.98907,
            1.0231, 1.0204, 1.0174, 1.0139, 1.0099, 1.0051, 1, 1.0104, 1.0057, 1.0044, 0.99776, 0.97799, 0.97933, 0.98236, 0.99461, 0.99219, 0.98172,
            1.016, 1.0142, 1.0121, 1.0097, 1.0069, 1.0036, 1, 1.0104, 1.0058, 1.0028, 0.99855, 0.98862, 0.98448, 0.99102, 0.99222, 0.99628, 0.98998,
            1.0258, 1.0229, 1.0195, 1.0155, 1.0111, 1.0057, 1, 1.0177, 1.0101, 1.0048, 0.9955, 0.98173, 0.98755, 0.98875, 0.99517, 0.99396, 0.9989,
            1.0288, 1.0255, 1.0217, 1.0173, 1.0124, 1.0064, 1, 1.0024, 0.98602, 0.96352, 0.93725, 0.92014, 0.92898, 0.93356, 0.94303, 0.93661, 0.9187,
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
