#pragma once

// The compact form of a baked drum that the plugin reads (docs/BUILDS.md, "The packed kit"). The JSON bakes in
// resources/bake/ stay the source (tools/bake_kit.py writes them): at build time tools/pack_bake packs the whole kit,
// and the plugin unpacks each drum to the same JSON tree, which parseDrum() and parseKitHeader() (plugin/dsp/KitData.h)
// turn into the same KitData as the JSON would give.
//
// Cymbalis's packed bake (its plugin/PackedBake.h, format 1) with Tympanis's own magic; format 2 since 2026-12-28 (Kris:
// the plugin smaller, the sound bit for bit), with the kit's grids stored once. Little-endian.
//
// A drum's pack, <key>.bake.pack:
//   0   8 bytes  "TYMPPACK"
//   8   u32      format version (2)
//   12  u32      0 (reserved)
//   16  u64      payload size, uncompressed
//   24  u64      payload checksum: FNV-1a 64 of the uncompressed payload
//   32  u64      the shapes its grids are in: their checksum (shapes.pack's, below), or 0 when it has no grid
//   40  ...      the payload, zlib-compressed (juce::GZIPCompressorOutputStream)
// The payload is the JSON tree, one value after another, each led by a tag byte: null, false, true; a number (f64); a
// string (u32 length, UTF-8 bytes); an array (u32 count, values); an object (u32 count, then per member u32 key length,
// key bytes, value). An array of numbers only is stored whole, as f64 or, when every value is exactly an int32, as i32.
// A grid (a member named shape2_grid, or a member of the object named strike_gain_grid: an array of rows of numbers,
// every row as long, as many rows as the shapes have) is stored as its columns' numbers in the kit's shapes: u32 rows,
// u32 columns, a u32 index per column. Every number keeps its exact bits.
//
// The kit's shapes, shapes.pack (one per kit): every different grid column of all the drums, once, in the order they
// first come (the drums in the packer's order, each tree in its order, each grid left to right):
//   0   8 bytes  "TYMPSHAP"
//   8   u32      format version (2)
//   12  u32      rows: the numbers in a column
//   16  u64      payload size, uncompressed: columns x rows x 8
//   24  u64      payload checksum: FNV-1a 64 of the uncompressed payload (the shapes' own name in the drums' packs)
//   32  u64      columns
//   40  ...      the payload, zlib-compressed: the columns' numbers, column after column, as eight planes, byte 0 of
//                every number's bits first, then byte 1, ... byte 7 (zlib finds the slowly changing high bytes)

#include <juce_core/juce_core.h>

#include "dsp/Json.h"

#include <string>
#include <vector>

namespace tympanis::packed
{

// The resource name of a bake's packed form: tom1.bake.json -> tom1.bake.pack.
juce::String resourceName (const juce::String& bakeFile);

// The kit's shapes' file, beside the drums' packs.
constexpr const char* kShapesFile = "shapes.pack";

// The kit's shapes: every different grid column of its drums, `rows` numbers each.
struct Shapes
{
    juce::uint32 rows = 0;
    std::vector<double> values;   // column c is values[c * rows .. (c + 1) * rows)
    juce::uint64 checksum = 0;    // of the packed payload; what each drum's pack names
    size_t columns() const noexcept { return rows == 0 ? 0 : values.size() / rows; }
};

// The shapes of these bakes' trees (the drums in this order): every grid's columns, each different one once. Throws
// std::runtime_error if the grids differ in their number of rows.
Shapes collectShapes (const std::vector<const json::Value*>& trees);

// The shapes' packed form, and back (throws, naming `name`, on damage or another format version). The checksum is set
// by both.
juce::MemoryBlock packShapes (Shapes& shapes);
Shapes unpackShapes (const void* data, size_t size, const std::string& name);

// The packed form of a bake's JSON tree, its grids as columns of `shapes` (which must hold every one of them), or none
// with null (no grid is then looked for). Throws std::runtime_error if a grid's column isn't in the shapes.
juce::MemoryBlock pack (const json::Value& root, const Shapes* shapes = nullptr);

// The JSON tree of a packed bake. Throws std::runtime_error, naming `name`, when the data is not a packed bake, has
// another format version, fails its checksum, or was packed with other shapes than `shapes` (or with shapes and none
// is given).
json::Value unpack (const void* data, size_t size, const std::string& name, const Shapes* shapes = nullptr);

// The same tree, bit for bit: the same types, member order, strings and number bits.
bool identical (const json::Value& a, const json::Value& b);

} // namespace tympanis::packed
