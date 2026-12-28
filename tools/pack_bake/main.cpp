// modalis_pack_bake — packs the baked kit (JSON, written by tools/bake_kit.py) into the compact form the plugin reads
// (plugin/PackedBake.h, format 2): every drum's pack, and the kit's shapes, its grids' columns each stored once for the
// whole kit. CMake runs it on every bake in resources/bake/ at once when it builds the kit's packs.
//
//   modalis_pack_bake --kit OUT_DIR IN.bake.json ...
//
// It writes OUT_DIR/<name>.bake.pack for each bake and OUT_DIR/shapes.pack. It checks its own output before writing
// any of it: the shapes must unpack to the same columns, bit for bit; every packed bake must unpack, with them, to the
// same JSON tree, bit for bit, and that tree must load (kit.bake.json as the kit header, any other bake as a drum).
// Otherwise the build fails here.
#include "PackedBake.h"
#include "dsp/KitData.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 4 || std::string (argv[1]) != "--kit")
    {
        std::fprintf (stderr, "usage: modalis_pack_bake --kit OUT_DIR IN.bake.json ...\n");
        return 2;
    }
    namespace packed = tympanis::packed;
    try
    {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        std::vector<juce::File> ins;
        std::vector<tympanis::json::Value> roots;
        for (int i = 3; i < argc; ++i)
        {
            ins.push_back (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]));
            roots.push_back (tympanis::json::parseFile (ins.back().getFullPathName().toStdString()));
        }
        std::vector<const tympanis::json::Value*> trees;
        for (const auto& r : roots)
            trees.push_back (&r);

        // the kit's shapes, checked to unpack to the same numbers, bit for bit
        auto shapes = packed::collectShapes (trees);
        const auto shapesPacked = packed::packShapes (shapes);
        const auto shapesBack = packed::unpackShapes (shapesPacked.getData(), shapesPacked.getSize(), packed::kShapesFile);
        if (shapesBack.rows != shapes.rows || shapesBack.checksum != shapes.checksum || shapesBack.values.size() != shapes.values.size()
            || std::memcmp (shapesBack.values.data(), shapes.values.data(), shapes.values.size() * sizeof (double)) != 0)
            throw std::runtime_error (std::string (packed::kShapesFile) + ": the packed shapes do not unpack to the same numbers");

        // every bake, packed against them, checked to unpack to the same tree and to load
        std::vector<juce::MemoryBlock> packs;
        size_t jsonBytes = 0, packBytes = shapesPacked.getSize();
        for (size_t i = 0; i < ins.size(); ++i)
        {
            const auto name = ins[i].getFileName().toStdString();
            packs.push_back (packed::pack (roots[i], &shapes));
            const auto back = packed::unpack (packs.back().getData(), packs.back().getSize(), name, &shapesBack);
            if (! packed::identical (roots[i], back))
                throw std::runtime_error (name + ": the packed bake does not unpack to the same JSON");
            if (name == "kit.bake.json")
            {
                tympanis::KitData kit;
                std::vector<std::string> keys;
                tympanis::parseKitHeader (back, kit, keys);
            }
            else
            {
                (void) tympanis::parseDrum (back);
            }
            jsonBytes += (size_t) ins[i].getSize();
            packBytes += packs.back().getSize();
        }

        if (! dir.createDirectory())
            throw std::runtime_error ("cannot make " + dir.getFullPathName().toStdString());
        if (! dir.getChildFile (packed::kShapesFile).replaceWithData (shapesPacked.getData(), shapesPacked.getSize()))
            throw std::runtime_error ("cannot write " + dir.getChildFile (packed::kShapesFile).getFullPathName().toStdString());
        for (size_t i = 0; i < ins.size(); ++i)
        {
            const auto out = dir.getChildFile (packed::resourceName (ins[i].getFileName()));
            if (! out.replaceWithData (packs[i].getData(), packs[i].getSize()))
                throw std::runtime_error ("cannot write " + out.getFullPathName().toStdString());
            std::printf ("%s: %lld bytes of JSON, %lld bytes packed\n", ins[i].getFileName().toRawUTF8(), (long long) ins[i].getSize(),
                         (long long) packs[i].getSize());
        }
        std::printf ("%s: %zu different grid columns of %u numbers, %lld bytes packed\n", packed::kShapesFile, shapes.columns(),
                     shapes.rows, (long long) shapesPacked.getSize());
        std::printf ("the kit: %zu bakes, %zu bytes of JSON, %zu bytes packed\n", ins.size(), jsonBytes, packBytes);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "modalis_pack_bake: %s\n", e.what());
        return 1;
    }
}
