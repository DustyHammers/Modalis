#include "PackedBake.h"

#include <stdexcept>

#include <cstring>
#include <limits>
#include <unordered_map>

namespace tympanis::packed
{

namespace
{
constexpr char kMagic[8] = { 'T', 'Y', 'M', 'P', 'P', 'A', 'C', 'K' };
constexpr char kShapesMagic[8] = { 'T', 'Y', 'M', 'P', 'S', 'H', 'A', 'P' };
constexpr juce::uint32 kFormatVersion = 2;   // 1 until 2026-12-28: the grids in each drum's pack
constexpr size_t kHeaderSize = 40;
constexpr juce::uint64 kMaxPayload = 512u * 1024u * 1024u; // far above any bake

enum Tag : juce::uint8
{
    tagNull = 0,
    tagFalse = 1,
    tagTrue = 2,
    tagNumber = 3,
    tagString = 4,
    tagArray = 5,
    tagObject = 6,
    tagF64Array = 7, // an array of numbers only
    tagI32Array = 8, // an array of numbers that are all exactly int32
    tagGrid = 9      // a grid, its columns in the kit's shapes (format 2)
};

juce::uint64 fnv1a64 (const void* data, size_t size)
{
    juce::uint64 h = 0xcbf29ce484222325ULL;
    const auto* p = static_cast<const juce::uint8*> (data);
    for (size_t i = 0; i < size; ++i)
    {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

juce::uint64 bitsOf (double x)
{
    juce::uint64 u;
    std::memcpy (&u, &x, sizeof u);
    return u;
}

bool isExactInt32 (double x)
{
    if (! (x >= (double) std::numeric_limits<juce::int32>::min() && x <= (double) std::numeric_limits<juce::int32>::max()))
        return false;
    return bitsOf ((double) (juce::int32) x) == bitsOf (x); // also keeps -0.0 out
}

bool numbersOnly (const std::vector<json::Value>& items)
{
    for (const auto& v : items)
        if (! v.isNumber())
            return false;
    return ! items.empty();
}

// A grid's rows and columns, or false: an array of rows of numbers only, every row as long (none empty).
bool gridShape (const json::Value& v, size_t& rows, size_t& cols)
{
    if (! v.isArray() || v.array().empty())
        return false;
    rows = v.array().size();
    cols = 0;
    for (const auto& r : v.array())
    {
        if (! r.isArray() || ! numbersOnly (r.array()) || (cols != 0 && r.array().size() != cols))
            return false;
        cols = r.array().size();
    }
    return true;
}

// A member that is a grid when it has a grid's shape: shape2_grid, or (inside) strike_gain_grid's members.
bool gridKey (const std::string& key) { return key == "shape2_grid"; }
bool gridsKey (const std::string& key) { return key == "strike_gain_grid"; }

// Every grid in a tree, in its order (each object's members in order, arrays' items in order).
template <typename F>
void forEachGrid (const json::Value& v, F&& f)
{
    size_t rows = 0, cols = 0;
    if (v.isArray())
        for (const auto& x : v.array())
            forEachGrid (x, f);
    if (! v.isObject())
        return;
    for (const auto& [key, x] : v.object())
    {
        if (gridKey (key) && gridShape (x, rows, cols))
            f (x, rows, cols);
        else if (gridsKey (key) && x.isObject())
        {
            for (const auto& [art, g] : x.object())
            {
                if (gridShape (g, rows, cols))
                    f (g, rows, cols);
                else
                    forEachGrid (g, f);
            }
        }
        else
            forEachGrid (x, f);
    }
}

// A grid column's numbers' bits, as a key.
std::string columnKey (const json::Value& grid, size_t c)
{
    std::string k;
    k.resize (grid.array().size() * sizeof (juce::uint64));
    size_t at = 0;
    for (const auto& r : grid.array())
    {
        const juce::uint64 u = bitsOf (r.array()[c].number());
        std::memcpy (&k[at], &u, sizeof u);
        at += sizeof u;
    }
    return k;
}
std::string columnKey (const double* values, size_t rows)
{
    std::string k;
    k.resize (rows * sizeof (juce::uint64));
    for (size_t i = 0; i < rows; ++i)
    {
        const juce::uint64 u = bitsOf (values[i]);
        std::memcpy (&k[i * sizeof u], &u, sizeof u);
    }
    return k;
}

void writeCount (juce::MemoryOutputStream& out, size_t n)
{
    if (n > std::numeric_limits<juce::uint32>::max())
        throw std::runtime_error ("packed bake: too many items");
    out.writeInt ((int) (juce::uint32) n); // little-endian
}

void writeText (juce::MemoryOutputStream& out, const std::string& s)
{
    writeCount (out, s.size());
    out.write (s.data(), s.size());
}

// Writes the payload; grids as columns of the shapes, when it has them.
class Writer
{
public:
    Writer (juce::MemoryOutputStream& o, const Shapes* s) : out (o), shapes (s)
    {
        if (shapes != nullptr)
            for (size_t c = 0; c < shapes->columns(); ++c)
                index.emplace (columnKey (shapes->values.data() + c * shapes->rows, shapes->rows), (juce::uint32) c);
    }

    void value (const json::Value& v)
    {
        switch (v.type())
        {
            case json::Value::Type::Null: out.writeByte ((char) tagNull); return;
            case json::Value::Type::Bool: out.writeByte ((char) (v.boolean() ? tagTrue : tagFalse)); return;
            case json::Value::Type::Number:
                out.writeByte ((char) tagNumber);
                out.writeDouble (v.number()); // the double's bits, little-endian
                return;
            case json::Value::Type::String:
                out.writeByte ((char) tagString);
                writeText (out, v.string());
                return;
            case json::Value::Type::Array:
            {
                const auto& items = v.array();
                if (numbersOnly (items))
                {
                    bool ints = true;
                    for (const auto& x : items)
                        ints = ints && isExactInt32 (x.number());
                    out.writeByte ((char) (ints ? tagI32Array : tagF64Array));
                    writeCount (out, items.size());
                    for (const auto& x : items)
                    {
                        if (ints)
                            out.writeInt ((int) (juce::int32) x.number());
                        else
                            out.writeDouble (x.number());
                    }
                    return;
                }
                out.writeByte ((char) tagArray);
                writeCount (out, items.size());
                for (const auto& x : items)
                    value (x);
                return;
            }
            case json::Value::Type::Object:
                out.writeByte ((char) tagObject);
                writeCount (out, v.object().size());
                for (const auto& [key, x] : v.object())
                {
                    writeText (out, key);
                    if (shapes != nullptr && gridKey (key))
                        gridOr (x);
                    else if (shapes != nullptr && gridsKey (key) && x.isObject())
                    {
                        out.writeByte ((char) tagObject);
                        writeCount (out, x.object().size());
                        for (const auto& [art, g] : x.object())
                        {
                            writeText (out, art);
                            gridOr (g);
                        }
                    }
                    else
                        value (x);
                }
                return;
        }
    }

private:
    // a grid as its columns' indices in the shapes; anything else as it is
    void gridOr (const json::Value& v)
    {
        size_t rows = 0, cols = 0;
        if (! gridShape (v, rows, cols))
        {
            value (v);
            return;
        }
        if (rows != shapes->rows)
            throw std::runtime_error ("packed bake: a grid has " + std::to_string (rows) + " rows, the shapes "
                                      + std::to_string (shapes->rows));
        ++grids;
        out.writeByte ((char) tagGrid);
        writeCount (out, rows);
        writeCount (out, cols);
        for (size_t c = 0; c < cols; ++c)
        {
            const auto it = index.find (columnKey (v, c));
            if (it == index.end())
                throw std::runtime_error ("packed bake: a grid column is not in the shapes");
            out.writeInt ((int) it->second);
        }
    }

public:
    size_t grids = 0;   // written as columns of the shapes

private:
    juce::MemoryOutputStream& out;
    const Shapes* shapes;
    std::unordered_map<std::string, juce::uint32> index;
};

// Reads the payload, every read checked against its end.
class Reader
{
public:
    Reader (const juce::uint8* data, size_t size, const std::string& n, const Shapes* s)
        : p (data), end (data + size), name (n), shapes (s) {}

    json::Value value (int depth)
    {
        if (depth > 64)
            damaged ("nesting too deep");
        const auto tag = byte();
        switch (tag)
        {
            case tagNull: return json::Value::makeNull();
            case tagFalse: return json::Value::makeBool (false);
            case tagTrue: return json::Value::makeBool (true);
            case tagNumber: return json::Value::makeNumber (f64());
            case tagString: return json::Value::makeString (text());
            case tagArray:
            {
                const auto n = count (1);
                std::vector<json::Value> items;
                items.reserve (n);
                for (size_t i = 0; i < n; ++i)
                    items.push_back (value (depth + 1));
                return json::Value::makeArray (std::move (items));
            }
            case tagObject:
            {
                const auto n = count (5);
                std::vector<std::pair<std::string, json::Value>> members;
                members.reserve (n);
                for (size_t i = 0; i < n; ++i)
                {
                    auto key = text();
                    members.emplace_back (std::move (key), value (depth + 1));
                }
                return json::Value::makeObject (std::move (members));
            }
            case tagF64Array:
            case tagI32Array:
            {
                const bool ints = tag == tagI32Array;
                const auto n = count (ints ? 4 : 8);
                std::vector<json::Value> items;
                items.reserve (n);
                for (size_t i = 0; i < n; ++i)
                    items.push_back (json::Value::makeNumber (ints ? (double) i32() : f64()));
                return json::Value::makeArray (std::move (items));
            }
            case tagGrid:
            {
                if (shapes == nullptr)
                    damaged ("a grid with no shapes");
                const auto rows = count (0);
                const auto cols = count (4);
                if (rows != shapes->rows || cols == 0)
                    damaged ("a grid unlike the shapes");
                std::vector<const double*> col (cols);
                for (size_t c = 0; c < cols; ++c)
                {
                    const auto k = u32();
                    if (k >= shapes->columns())
                        damaged ("a grid column past the shapes");
                    col[c] = shapes->values.data() + (size_t) k * rows;
                }
                std::vector<json::Value> grid;
                grid.reserve (rows);
                for (size_t r = 0; r < rows; ++r)
                {
                    std::vector<json::Value> row;
                    row.reserve (cols);
                    for (size_t c = 0; c < cols; ++c)
                        row.push_back (json::Value::makeNumber (col[c][r]));
                    grid.push_back (json::Value::makeArray (std::move (row)));
                }
                return json::Value::makeArray (std::move (grid));
            }
            default: damaged ("unknown tag");
        }
    }

    bool atEnd() const { return p == end; }

    [[noreturn]] void damaged (const char* what) const
    {
        throw std::runtime_error (name + ": the packed bake is damaged (" + what + ")");
    }

private:
    const juce::uint8* need (size_t n)
    {
        if ((size_t) (end - p) < n)
            damaged ("truncated");
        const auto* at = p;
        p += n;
        return at;
    }
    juce::uint8 byte() { return *need (1); }
    juce::uint32 u32() { return juce::ByteOrder::littleEndianInt (need (4)); }
    juce::int32 i32() { return (juce::int32) u32(); }
    double f64()
    {
        const juce::uint64 u = juce::ByteOrder::littleEndianInt64 (need (8));
        double x;
        std::memcpy (&x, &u, sizeof x);
        return x;
    }
    // A count of items at least `minBytes` each: more than the rest of the payload holds
    // means damage, not a huge allocation.
    size_t count (size_t minBytes)
    {
        const size_t n = u32();
        if (minBytes > 0 && n > (size_t) (end - p) / minBytes)
            damaged ("bad count");
        return n;
    }
    std::string text()
    {
        const size_t n = count (1);
        const auto* s = need (n);
        return std::string (reinterpret_cast<const char*> (s), n);
    }

    const juce::uint8* p;
    const juce::uint8* const end;
    const std::string& name;
    const Shapes* shapes;
};

// zlib-compressed bytes behind a header, and back (the size and checksum checked)
void compressInto (juce::MemoryOutputStream& out, const void* data, size_t size)
{
    juce::GZIPCompressorOutputStream zlib (out, 9); // zlib format; finished when it goes
    zlib.write (data, size);
}
std::vector<juce::uint8> decompress (const juce::uint8* bytes, size_t size, juce::uint64 payloadSize, juce::uint64 checksum,
                                     const std::string& name)
{
    if (payloadSize > kMaxPayload)
        throw std::runtime_error (name + ": the packed bake is damaged (bad size)");
    std::vector<juce::uint8> payload ((size_t) payloadSize);
    {
        juce::MemoryInputStream source (bytes + kHeaderSize, size - kHeaderSize, false);
        juce::GZIPDecompressorInputStream zlib (&source, false, juce::GZIPDecompressorInputStream::zlibFormat,
                                                (juce::int64) payloadSize);
        size_t got = 0;
        while (got < payload.size())
        {
            const int n = zlib.read (payload.data() + got, (int) std::min<size_t> (payload.size() - got, 1 << 20));
            if (n <= 0)
                break;
            got += (size_t) n;
        }
        if (got != payload.size())
            throw std::runtime_error (name + ": the packed bake is damaged (it does not decompress to its size)");
    }
    if (fnv1a64 (payload.data(), payload.size()) != checksum)
        throw std::runtime_error (name + ": the packed bake fails its checksum");
    return payload;
}
void checkVersion (const juce::uint8* bytes, const std::string& name)
{
    const auto version = juce::ByteOrder::littleEndianInt (bytes + 8);
    if (version != kFormatVersion)
        throw std::runtime_error (name + ": packed bake format " + std::to_string (version) + ", this plugin reads format "
                                  + std::to_string (kFormatVersion));
}
} // namespace

juce::String resourceName (const juce::String& bakeFile)
{
    return bakeFile.upToLastOccurrenceOf (".json", false, false) + ".pack";
}

Shapes collectShapes (const std::vector<const json::Value*>& trees)
{
    Shapes s;
    std::unordered_map<std::string, juce::uint32> seen;
    for (const auto* t : trees)
        forEachGrid (*t, [&] (const json::Value& g, size_t rows, size_t cols) {
            if (s.rows == 0)
                s.rows = (juce::uint32) rows;
            if (rows != s.rows)
                throw std::runtime_error ("packed bake: grids of " + std::to_string (rows) + " and " + std::to_string (s.rows)
                                          + " rows");
            for (size_t c = 0; c < cols; ++c)
                if (seen.emplace (columnKey (g, c), (juce::uint32) s.columns()).second)
                    for (const auto& r : g.array())
                        s.values.push_back (r.array()[c].number());
        });
    return s;
}

juce::MemoryBlock packShapes (Shapes& shapes)
{
    // eight planes: byte b of every number's bits
    const size_t n = shapes.values.size();
    std::vector<juce::uint8> payload (n * 8);
    for (size_t i = 0; i < n; ++i)
    {
        const juce::uint64 u = bitsOf (shapes.values[i]);
        for (size_t b = 0; b < 8; ++b)
            payload[b * n + i] = (juce::uint8) (u >> (8 * b));
    }
    shapes.checksum = fnv1a64 (payload.data(), payload.size());
    juce::MemoryOutputStream out;
    out.write (kShapesMagic, sizeof kShapesMagic);
    out.writeInt ((int) kFormatVersion);
    out.writeInt ((int) shapes.rows);
    out.writeInt64 ((juce::int64) payload.size());
    out.writeInt64 ((juce::int64) shapes.checksum);
    out.writeInt64 ((juce::int64) shapes.columns());
    compressInto (out, payload.data(), payload.size());
    return out.getMemoryBlock();
}

Shapes unpackShapes (const void* data, size_t size, const std::string& name)
{
    const auto* bytes = static_cast<const juce::uint8*> (data);
    if (data == nullptr || size < kHeaderSize || std::memcmp (bytes, kShapesMagic, sizeof kShapesMagic) != 0)
        throw std::runtime_error (name + ": not the kit's packed shapes");
    checkVersion (bytes, name);
    Shapes s;
    s.rows = juce::ByteOrder::littleEndianInt (bytes + 12);
    const auto payloadSize = juce::ByteOrder::littleEndianInt64 (bytes + 16);
    s.checksum = juce::ByteOrder::littleEndianInt64 (bytes + 24);
    const auto columns = juce::ByteOrder::littleEndianInt64 (bytes + 32);
    if (s.rows == 0 || payloadSize != columns * s.rows * 8)
        throw std::runtime_error (name + ": the packed shapes are damaged (bad size)");
    const auto payload = decompress (bytes, size, payloadSize, s.checksum, name);
    const size_t n = payload.size() / 8;
    s.values.resize (n);
    for (size_t i = 0; i < n; ++i)
    {
        juce::uint64 u = 0;
        for (size_t b = 0; b < 8; ++b)
            u |= (juce::uint64) payload[b * n + i] << (8 * b);
        std::memcpy (&s.values[i], &u, sizeof u);
    }
    return s;
}

juce::MemoryBlock pack (const json::Value& root, const Shapes* shapes)
{
    juce::MemoryOutputStream payload;
    Writer writer (payload, shapes);
    writer.value (root);

    juce::MemoryOutputStream out;
    out.write (kMagic, sizeof kMagic);
    out.writeInt ((int) kFormatVersion);
    out.writeInt (0);
    out.writeInt64 ((juce::int64) payload.getDataSize());
    out.writeInt64 ((juce::int64) fnv1a64 (payload.getData(), payload.getDataSize()));
    out.writeInt64 ((juce::int64) (writer.grids > 0 ? shapes->checksum : 0));   // a tree with no grid needs no shapes
    compressInto (out, payload.getData(), payload.getDataSize());
    return out.getMemoryBlock();
}

json::Value unpack (const void* data, size_t size, const std::string& name, const Shapes* shapes)
{
    const auto* bytes = static_cast<const juce::uint8*> (data);
    if (data == nullptr || size < kHeaderSize || std::memcmp (bytes, kMagic, sizeof kMagic) != 0)
        throw std::runtime_error (name + ": not a packed bake");
    checkVersion (bytes, name);
    const auto payloadSize = juce::ByteOrder::littleEndianInt64 (bytes + 16);
    const auto checksum = juce::ByteOrder::littleEndianInt64 (bytes + 24);
    const auto shapesWanted = juce::ByteOrder::littleEndianInt64 (bytes + 32);
    // packed with shapes: these must be the same ones (a grid's indices mean nothing in others)
    if (shapesWanted != 0 && (shapes == nullptr || shapes->checksum != shapesWanted))
        throw std::runtime_error (name + ": packed with other shapes than the kit's " + kShapesFile);
    const auto payload = decompress (bytes, size, payloadSize, checksum, name);

    Reader reader (payload.data(), payload.size(), name, shapesWanted != 0 ? shapes : nullptr);
    auto root = reader.value (0);
    if (! reader.atEnd())
        reader.damaged ("data after the end");
    return root;
}

bool identical (const json::Value& a, const json::Value& b)
{
    if (a.type() != b.type())
        return false;
    switch (a.type())
    {
        case json::Value::Type::Null: return true;
        case json::Value::Type::Bool: return a.boolean() == b.boolean();
        case json::Value::Type::Number: return bitsOf (a.number()) == bitsOf (b.number());
        case json::Value::Type::String: return a.string() == b.string();
        case json::Value::Type::Array:
        {
            const auto& x = a.array();
            const auto& y = b.array();
            if (x.size() != y.size())
                return false;
            for (size_t i = 0; i < x.size(); ++i)
                if (! identical (x[i], y[i]))
                    return false;
            return true;
        }
        case json::Value::Type::Object:
        {
            const auto& x = a.object();
            const auto& y = b.object();
            if (x.size() != y.size())
                return false;
            for (size_t i = 0; i < x.size(); ++i)
                if (x[i].first != y[i].first || ! identical (x[i].second, y[i].second))
                    return false;
            return true;
        }
    }
    return false;
}

} // namespace tympanis::packed
