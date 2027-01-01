// Based on xp3_inspect.py from capacitor1/xp3hxv4 (GPL-3.0); see CREDITS.md.
#include "Hxv4.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include <zlib.h>

namespace krkr::hxv4 {
    namespace {
        using u8 = std::uint8_t;
        using u32 = std::uint32_t;
        using u64 = std::uint64_t;

        // Key file operation numbers; see docs/subsystems/hxv4.md.
        enum Op : u32 {
            Stop,
            Recurse,
            AddImm,
            AddScratch,
            MulScratch,
            ScratchMinus,
            ShlScratch,
            ShrScratch,
            SubScratch,
            BitShuffle,
            SetImm,
            SetSeed,
            Dec,
            Inc,
            Neg,
            Not,
            TableImm,
            TableMasked,
            SubImm,
            StoreScratch,
            XorImm,
            OpCount
        };
        struct Step {
            u32 param, op;
        };
        struct Keys {
            std::array<u32, 6> holder{};
            std::vector<u32> context;
            std::array<std::vector<Step>, 128> lanes;
            u8 key[32]{}, nonce[2][24]{};
            std::u16string suffix;
        };
        Keys keys;
        bool loaded = false;

        u32 rotl(u32 v, int n) { return (v << n) | (v >> (32 - n)); }
        u32 rotr(u32 v, int n) { return (v >> n) | (v << (32 - n)); }
        u64 rotl64(u64 v, int n) { return (v << n) | (v >> (64 - n)); }
        u32 le32(const u8 *p) {
            return p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24;
        }
        u64 le64(const u8 *p) { return le32(p) | u64(le32(p + 4)) << 32; }

        struct Reader {
            const std::vector<u8> &data;
            std::size_t pos = 0;
            bool ok = true;

            const u8 *Take(std::size_t n) {
                if(!ok || n > data.size() - pos) {
                    ok = false;
                    return nullptr;
                }
                pos += n;
                return data.data() + pos - n;
            }
            u32 U32() {
                auto p = Take(4);
                return p ? le32(p) : 0;
            }
            // Serialized TJS values are big-endian.
            u64 Big(int n) {
                auto p = Take(n);
                u64 v = 0;
                for(int i = 0; p && i < n; ++i)
                    v = v << 8 | p[i];
                return v;
            }
            void Tag(u8 tag) { ok = Big(1) == tag && ok; }
            u32 Array() {
                Tag(0x81);
                return static_cast<u32>(Big(4));
            }
            u64 Integer() {
                Tag(4);
                return Big(8);
            }
            std::string Octet() {
                static const char digits[] = "0123456789abcdef";
                Tag(3);
                auto n = static_cast<u32>(Big(4));
                auto p = Take(n);
                std::string out;
                for(u32 i = 0; p && i < n; ++i) {
                    out += digits[p[i] >> 4];
                    out += digits[p[i] & 15];
                }
                return out;
            }
        };

        std::string Hex(const u8 *p, std::size_t n) {
            static const char digits[] = "0123456789abcdef";
            std::string out;
            out.reserve(n * 2);
            for(std::size_t i = 0; i < n; ++i) {
                out += digits[p[i] >> 4];
                out += digits[p[i] & 15];
            }
            return out;
        }

        void ChaChaRounds(u32 *x) {
            auto quarter = [x](int a, int b, int c, int d) {
                x[a] += x[b], x[d] = rotl(x[d] ^ x[a], 16);
                x[c] += x[d], x[b] = rotl(x[b] ^ x[c], 12);
                x[a] += x[b], x[d] = rotl(x[d] ^ x[a], 8);
                x[c] += x[d], x[b] = rotl(x[b] ^ x[c], 7);
            };
            for(int i = 0; i < 10; ++i) {
                quarter(0, 4, 8, 12), quarter(1, 5, 9, 13);
                quarter(2, 6, 10, 14), quarter(3, 7, 11, 15);
                quarter(0, 5, 10, 15), quarter(1, 6, 11, 12);
                quarter(2, 7, 8, 13), quarter(3, 4, 9, 14);
            }
        }
        void XChaCha20(const u8 *key, const u8 *nonce, u8 *data,
                       std::size_t size) {
            u32 init[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
            for(int i = 0; i < 8; ++i)
                init[4 + i] = le32(key + i * 4);
            for(int i = 0; i < 4; ++i)
                init[12 + i] = le32(nonce + i * 4);
            ChaChaRounds(init);
            for(int i = 0; i < 4; ++i)
                init[4 + i] = init[i], init[8 + i] = init[12 + i];
            init[0] = 0x61707865, init[1] = 0x3320646e;
            init[2] = 0x79622d32, init[3] = 0x6b206574;
            init[12] = 1, init[13] = 0; // block 0 is the Poly1305 key
            init[14] = le32(nonce + 16), init[15] = le32(nonce + 20);
            for(std::size_t pos = 0; pos < size; pos += 64, ++init[12]) {
                u32 x[16];
                std::memcpy(x, init, sizeof(x));
                ChaChaRounds(x);
                for(std::size_t i = 0; i < 64 && pos + i < size; ++i)
                    data[pos + i] ^=
                        u8((x[i / 4] + init[i / 4]) >> (i % 4 * 8));
            }
        }

        std::vector<u8> HashInput(const std::u16string &text) {
            std::vector<u8> out;
            for(const std::u16string *part : { &text, &std::as_const(keys.suffix) })
                for(char16_t c : *part)
                    out.push_back(u8(c)), out.push_back(u8(c >> 8));
            return out;
        }
        // SipHash-2-4 with an all-zero key
        std::string SipHash(std::vector<u8> in) {
            u64 v0 = 0x736f6d6570736575, v1 = 0x646f72616e646f6d,
                v2 = 0x6c7967656e657261, v3 = 0x7465646279746573;
            auto round = [&] {
                v0 += v1, v1 = rotl64(v1, 13) ^ v0, v0 = rotl64(v0, 32);
                v2 += v3, v3 = rotl64(v3, 16) ^ v2;
                v0 += v3, v3 = rotl64(v3, 21) ^ v0;
                v2 += v1, v1 = rotl64(v1, 17) ^ v2, v2 = rotl64(v2, 32);
            };
            const u8 length = u8(in.size());
            in.resize(in.size() / 8 * 8 + 8);
            in.back() = length;
            for(std::size_t i = 0; i < in.size(); i += 8) {
                const u64 m = le64(in.data() + i);
                v3 ^= m, round(), round(), v0 ^= m;
            }
            v2 ^= 0xff, round(), round(), round(), round();
            v0 ^= v1 ^ v2 ^ v3;
            u8 out[8];
            for(int i = 0; i < 8; ++i)
                out[i] = u8(v0 >> (i * 8));
            return Hex(out, 8);
        }
        // Unkeyed BLAKE2s-256
        std::string Blake2s(std::vector<u8> in) {
            static const u32 iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372,
                                       0xa54ff53a, 0x510e527f, 0x9b05688c,
                                       0x1f83d9ab, 0x5be0cd19 };
            static const u8 sigma[10][16] = {
                { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 },
                { 14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3 },
                { 11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4 },
                { 7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8 },
                { 9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13 },
                { 2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9 },
                { 12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11 },
                { 13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10 },
                { 6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5 },
                { 10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0 }
            };
            const std::size_t length = in.size();
            in.resize(std::max<std::size_t>(1, (length + 63) / 64) * 64);
            u32 h[8];
            std::copy(iv, iv + 8, h);
            h[0] ^= 0x01010020;
            for(std::size_t pos = 0; pos < in.size(); pos += 64) {
                const bool last = pos + 64 == in.size();
                const u64 count = last ? length : pos + 64;
                u32 v[16];
                std::copy(h, h + 8, v);
                std::copy(iv, iv + 8, v + 8);
                v[12] ^= u32(count), v[13] ^= u32(count >> 32);
                if(last)
                    v[14] = ~v[14];
                for(auto &s : sigma) {
                    auto mix = [&](int a, int b, int c, int d, int i) {
                        v[a] += v[b] + le32(&in[pos + s[i] * 4]);
                        v[d] = rotr(v[d] ^ v[a], 16);
                        v[c] += v[d], v[b] = rotr(v[b] ^ v[c], 12);
                        v[a] += v[b] + le32(&in[pos + s[i + 1] * 4]);
                        v[d] = rotr(v[d] ^ v[a], 8);
                        v[c] += v[d], v[b] = rotr(v[b] ^ v[c], 7);
                    };
                    mix(0, 4, 8, 12, 0), mix(1, 5, 9, 13, 2);
                    mix(2, 6, 10, 14, 4), mix(3, 7, 11, 15, 6);
                    mix(0, 5, 10, 15, 8), mix(1, 6, 11, 12, 10);
                    mix(2, 7, 8, 13, 12), mix(3, 4, 9, 14, 14);
                }
                for(int i = 0; i < 8; ++i)
                    h[i] ^= v[i] ^ v[i + 8];
            }
            u8 out[32];
            for(int i = 0; i < 32; ++i)
                out[i] = u8(h[i / 4] >> (i % 4 * 8));
            return Hex(out, 32);
        }

        u32 Run(const std::vector<Step> &steps, std::size_t &pc, u32 value,
                const u32 seed, u32 scratch) {
            auto table = [](u32 i) {
                return i < keys.context.size() ? keys.context[i] : 0;
            };
            while(pc < steps.size()) {
                const auto [p, op] = steps[pc++];
                switch(op) {
                    case Stop:
                        return value;
                    case Recurse:
                        value = Run(steps, pc, value, seed, scratch);
                        break;
                    case AddImm:
                        value += p;
                        break;
                    case AddScratch:
                        value += scratch;
                        break;
                    case MulScratch:
                        value *= scratch;
                        break;
                    case ScratchMinus:
                        value = scratch - value;
                        break;
                    case ShlScratch:
                        value <<= scratch & 15;
                        break;
                    case ShrScratch:
                        value >>= scratch & 15;
                        break;
                    case SubScratch:
                        value -= scratch;
                        break;
                    case BitShuffle:
                        value = (value & ~p) << 1 | ((p >> 1) & (value >> 1));
                        break;
                    case SetImm:
                        value = p;
                        break;
                    case SetSeed:
                        value = seed;
                        break;
                    case Dec:
                        --value;
                        break;
                    case Inc:
                        ++value;
                        break;
                    case Neg:
                        value = 0 - value;
                        break;
                    case Not:
                        value = ~value;
                        break;
                    case TableImm:
                        value = table(p);
                        break;
                    case TableMasked:
                        value = table(p & value);
                        break;
                    case SubImm:
                        value -= p;
                        break;
                    case StoreScratch:
                        scratch = value;
                        break;
                    case XorImm:
                        value ^= p;
                        break;
                    default:
                        break; // rejected by LoadKeys
                }
            }
            return value;
        }
        u64 Derive(u32 value) {
            const auto &lane = keys.lanes[value & 127];
            const u32 seed = value >> 7;
            std::size_t a = 0, b = 0;
            const u32 low = Run(lane, a, 0, seed, 0);
            return low | u64(Run(lane, b, 0, ~seed, 0)) << 32;
        }
    } // namespace

    bool HasKeys() { return loaded; }

    bool LoadKeys(const std::vector<u8> &data) {
        Reader in{ data };
        Keys next;
        auto magic = in.Take(8);
        if(!magic || std::memcmp(magic, "HXV4KEY1", 8) != 0)
            return false;
        for(auto &v : next.holder)
            v = in.U32();
        const u32 words = in.U32();
        if(words > 65536)
            return false;
        for(u32 i = 0; i < words; ++i)
            next.context.push_back(in.U32());
        for(auto &lane : next.lanes) {
            const u32 count = in.U32();
            if(count > 65536)
                return false;
            for(u32 i = 0; i < count; ++i) {
                Step step{ in.U32(), in.U32() };
                if(step.op >= OpCount)
                    return false;
                lane.push_back(step);
            }
        }
        for(auto [out, size] : { std::pair<u8 *, int>{ next.key, 32 },
                                 { next.nonce[0], 24 },
                                 { next.nonce[1], 24 } })
            if(auto p = in.Take(size))
                std::memcpy(out, p, size);
        const u32 suffix = in.U32();
        if(suffix > 256)
            return false;
        for(u32 i = 0; i < suffix; ++i)
            if(auto p = in.Take(2))
                next.suffix += char16_t(p[0] | p[1] << 8);
        if(!in.ok)
            return false;
        keys = std::move(next);
        return loaded = true;
    }

    bool DecodeTable(const std::vector<u8> &payload, unsigned flags,
                     std::vector<Record> &records) {
        // 16-byte Poly1305 tag, then ciphertext. The tag is not checked: the
        // zlib stream inside carries its own checksum, which wrong keys fail.
        if(!loaded || payload.size() < 21)
            return false;
        std::vector<u8> packed(payload.begin() + 16, payload.end());
        XChaCha20(keys.key, keys.nonce[flags & 1], packed.data(),
                  packed.size());
        uLongf size = le32(packed.data());
        if(size > 64 * 1024 * 1024)
            return false;
        std::vector<u8> table(size);
        if(uncompress(table.data(), &size, packed.data() + 4,
                      uLong(packed.size() - 4)) != Z_OK ||
           size != table.size())
            return false;

        Reader in{ table };
        std::vector<Record> out;
        for(u32 groups = in.Array() / 2; in.ok && groups; --groups) {
            const auto path = in.Octet();
            for(u32 files = in.Array() / 2; in.ok && files; --files) {
                Record r;
                r.name = path + "/" + in.Octet();
                in.ok = in.Array() == 2 && in.ok;
                const u64 place = in.Integer();
                r.entry = place & 0xffff;
                r.slot = place >> 16 & 0xffff;
                r.key = in.Integer();
                out.push_back(std::move(r));
            }
        }
        if(!in.ok)
            return false;
        records = std::move(out);
        return true;
    }

    Filter MakeFilter(u64 key, unsigned flags) {
        if(!(flags & 1))
            key ^= keys.holder[2] | u64(keys.holder[3]) << 32;
        Filter f;
        const u64 values[2] = { Derive(u32(key)), Derive(u32(key >> 32)) };
        Filter::Part *parts[2] = { &f.head, &f.tail };
        for(int i = 0; i < 2; ++i) {
            const u64 v = values[i];
            auto &part = *parts[i];
            part.pos[0] = v >> 48 & 0xffff;
            part.pos[1] = v >> 32 & 0xffff;
            if(part.pos[0] == part.pos[1])
                ++part.pos[1];
            part.fill = u8(v) ? u8(v) : 0xa5;
            part.mark[0] = u8(v >> 8);
            part.mark[1] = u8(v >> 16);
        }
        f.split = u32(keys.holder[5] + (keys.holder[4] & u32(key >> 16)));
        u64 chain = ~key;
        for(int i = 0; i < 16; ++i) {
            if(i % 8 == 0)
                chain = ~Derive(u32(chain));
            f.prefix[i] = u8(chain >> (56 - i % 8 * 8));
        }
        return f;
    }

    void Filter::ApplyPart(const Part &part, u8 *data, std::size_t size,
                           u64 offset) {
        for(std::size_t i = 0; i < size; ++i)
            data[i] ^= part.fill;
        for(int i = 0; i < 2; ++i)
            if(part.pos[i] >= offset && part.pos[i] - offset < size)
                data[part.pos[i] - offset] ^= part.mark[i];
    }

    void Filter::Apply(u8 *data, std::size_t size, u64 offset) const {
        for(u64 i = offset; i < 16 && i - offset < size; ++i)
            data[i - offset] ^= prefix[i];
        const std::size_t first = split <= offset
            ? 0
            : std::size_t(std::min<u64>(size, split - offset));
        ApplyPart(head, data, first, offset);
        ApplyPart(tail, data + first, size - first, offset + first);
    }

    std::string HashPath(const std::u16string &path) {
        return SipHash(HashInput(path));
    }
    std::string HashFile(const std::u16string &file) {
        return Blake2s(HashInput(file));
    }
    std::string HashName(const std::u16string &name) {
        const auto slash = name.rfind(u'/') + 1; // npos + 1 == 0
        return HashPath(name.substr(0, slash)) + "/" +
            HashFile(name.substr(slash));
    }
} // namespace krkr::hxv4
