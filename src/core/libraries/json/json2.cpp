// SPDX-License-Identifier: GPL-2.0-or-later
// HLE of the libSceJson2 functions imported by CUSA41300.
// Each guest C++ object holds one host pointer in its first 8 bytes.
#include <charconv>
#include <cmath>
#include "common/elf_info.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common/logging/log.h"
#include "common/types.h"
#include "core/emulator_settings.h"
#include "core/libraries/json/json2.h"
#include "core/libraries/libs.h"
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
#include "core/guest_cpu/guest_callback.h"
#endif

namespace Libraries::Json2 {
namespace {

enum Type : u32 { Null, Boolean, Integer, UInteger, Real, Str, Arr, Obj };
constexpr s32 ParseError = static_cast<s32>(0x80920101); // any negative value means failure
constexpr int MaxDepth = 128;
constexpr size_t MaxInput = 16 * 1024 * 1024;

struct Node;
struct Value { Node* n; };
struct String { std::string* s; };
struct Array { std::vector<Value*>* a; };
struct Object { std::map<std::string, Value>* o; };
struct Iter { Value* const* p; };

struct Node {
    Type type{Null};
    bool b{};
    s64 i{};
    u64 u{};
    double d{};
    String str{};
    Array arr{};
    Object obj{};
};

// Lazy accessors: zero-filled guest objects behave as empty ones.
std::string& S(String* x) { if (!x->s) x->s = new std::string; return *x->s; }
std::vector<Value*>& A(Array* x) { if (!x->a) x->a = new std::vector<Value*>; return *x->a; }
std::map<std::string, Value>& O(Object* x) {
    if (!x->o) x->o = new std::map<std::string, Value>;
    return *x->o;
}
Node& N(Value* v) { if (!v->n) v->n = new Node; return *v->n; }

void Destroy(Node* n);
Node* Clone(const Node* src);
void FreeArray(Array* x) {
    if (x->a) for (Value* v : *x->a) { Destroy(v->n); delete v; }
    delete x->a;
    x->a = nullptr;
}
void FreeObject(Object* x) {
    if (x->o) for (auto& [k, v] : *x->o) Destroy(v.n);
    delete x->o;
    x->o = nullptr;
}
void Destroy(Node* n) {
    if (!n) return;
    delete n->str.s;
    FreeArray(&n->arr);
    FreeObject(&n->obj);
    delete n;
}
void CopyArray(Array* dst, const Array* src) {
    if (src->a) for (const Value* v : *src->a) A(dst).push_back(new Value{Clone(v->n)});
}
void CopyObject(Object* dst, const Object* src) {
    if (src->o) for (const auto& [k, v] : *src->o) O(dst).emplace(k, Value{Clone(v.n)});
}
Node* Clone(const Node* src) {
    Node* n = new Node;
    if (!src) return n;
    n->type = src->type; n->b = src->b; n->i = src->i; n->u = src->u; n->d = src->d;
    if (src->str.s) n->str.s = new std::string(*src->str.s);
    CopyArray(&n->arr, &src->arr);
    CopyObject(&n->obj, &src->obj);
    return n;
}
// Replace the node only after the new one is built, so self-assignment is safe.
void Assign(Value* v, Node* n) { Node* old = v->n; v->n = n; Destroy(old); }

Node* Make(Type t) { Node* n = new Node; n->type = t; return n; }
Node* MakeBool(bool x) { Node* n = Make(Boolean); n->b = x; return n; }
Node* MakeInt(s64 x) { Node* n = Make(Integer); n->i = x; n->u = static_cast<u64>(x); n->d = static_cast<double>(x); return n; }
Node* MakeUInt(u64 x) { Node* n = Make(UInteger); n->u = x; n->i = static_cast<s64>(x); n->d = static_cast<double>(x); return n; }
Node* MakeReal(double x) {
    Node* n = Make(Real);
    n->d = x;
    if (std::isfinite(x) && std::fabs(x) < 9.2e18) { n->i = static_cast<s64>(x); n->u = static_cast<u64>(n->i); }
    return n;
}

// ---- Parser ----
struct Reader {
    const char* p;
    const char* end;
    void Skip() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p; }
    bool Eat(char c) { Skip(); if (p < end && *p == c) { ++p; return true; } return false; }
    bool Word(const char* w) {
        const char* q = p;
        for (; *w; ++w, ++q) if (q >= end || *q != *w) return false;
        p = q;
        return true;
    }
    bool Hex(u32& out) {
        if (end - p < 4) return false;
        out = 0;
        for (int k = 0; k < 4; ++k, ++p) {
            const char c = *p;
            out <<= 4;
            if (c >= '0' && c <= '9') out |= c - '0';
            else if (c >= 'a' && c <= 'f') out |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') out |= c - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool Text(std::string& out) {
        if (!Eat('"')) return false;
        while (p < end) {
            const char c = *p++;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (p >= end) return false;
            const char e = *p++;
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case '"': case '\\': case '/': out += e; break;
            case 'u': {
                u32 cp, lo;
                if (!Hex(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00) {
                    if (!Word("\\u") || !Hex(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                if (cp >= 0xDC00 && cp <= 0xDFFF) return false;
                if (cp < 0x80) out += static_cast<char>(cp);
                else {
                    const int extra = cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
                    out += static_cast<char>((0xF00 >> (extra + 1) & 0xFF) | (cp >> (6 * extra)));
                    for (int k = extra - 1; k >= 0; --k) out += static_cast<char>(0x80 | ((cp >> (6 * k)) & 0x3F));
                }
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    Node* Parse(int depth) {
        Skip();
        if (p >= end || depth > MaxDepth) return nullptr;
        if (*p == '"') {
            Node* n = Make(Str);
            if (Text(S(&n->str))) return n;
            Destroy(n);
            return nullptr;
        }
        if (Eat('[')) {
            Node* n = Make(Arr);
            if (Eat(']')) return n;
            do {
                Node* c = Parse(depth + 1);
                if (!c) { Destroy(n); return nullptr; }
                A(&n->arr).push_back(new Value{c});
            } while (Eat(','));
            if (Eat(']')) return n;
            Destroy(n);
            return nullptr;
        }
        if (Eat('{')) {
            Node* n = Make(Obj);
            if (Eat('}')) return n;
            do {
                std::string key;
                Skip();
                Node* c = Text(key) && Eat(':') ? Parse(depth + 1) : nullptr;
                if (!c) { Destroy(n); return nullptr; }
                Assign(&O(&n->obj)[key], c);
            } while (Eat(','));
            if (Eat('}')) return n;
            Destroy(n);
            return nullptr;
        }
        if (Word("true")) return MakeBool(true);
        if (Word("false")) return MakeBool(false);
        if (Word("null")) return Make(Null);
        const char* start = p;
        const auto digits = [&] {
            const char* first = p;
            while (p < end && *p >= '0' && *p <= '9') ++p;
            return first != p;
        };
        if (*p == '-') ++p;
        if (p < end && *p == '0') ++p;
        else if (!digits()) return nullptr;
        bool real = false;
        if (p < end && *p == '.') {
            real = true;
            ++p;
            if (!digits()) return nullptr;
        }
        if (p < end && (*p == 'e' || *p == 'E')) {
            real = true;
            ++p;
            if (p < end && (*p == '+' || *p == '-')) ++p;
            if (!digits()) return nullptr;
        }
        const auto read = [&](auto value, auto make) -> Node* {
            const auto result = std::from_chars(start, p, value);
            return result.ec == std::errc{} && result.ptr == p ? make(value) : nullptr;
        };
        if (real) return read(double{}, MakeReal);
        if (*start == '-') return read(s64{}, MakeInt);
        return read(u64{}, MakeUInt);
    }
};

s32 ParseInto(Value* out, const char* data, size_t size) {
    Reader r{data, data + size};
    if (size >= 3 && data[0] == '\xEF' && data[1] == '\xBB' && data[2] == '\xBF') r.p += 3;
    Node* n = r.Parse(0);
    if (n) {
        r.Skip();
        if (r.p != r.end && (r.end - r.p != 1 || *r.p != '\0')) { Destroy(n); n = nullptr; }
    }
    if (!n) { Assign(out, Make(Null)); return ParseError; }
    Assign(out, n);
    return 0;
}

void Quote(std::string& out, const std::string& s) {
    out += '"';
    for (const unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
        else out += static_cast<char>(c);
    }
    out += '"';
}
void Write(std::string& out, const Node* n) {
    const char* sep = "";
    switch (n ? n->type : Null) {
    case Null: out += "null"; break;
    case Boolean: out += n->b ? "true" : "false"; break;
    case Integer: out += std::to_string(n->i); break;
    case UInteger: out += std::to_string(n->u); break;
    case Real: {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.17g", n->d);
        out += std::isfinite(n->d) ? buf : "null";
        break;
    }
    case Str: Quote(out, n->str.s ? *n->str.s : std::string{}); break;
    case Arr:
        out += '[';
        if (n->arr.a) for (const Value* v : *n->arr.a) { out += sep; sep = ","; Write(out, v->n); }
        out += ']';
        break;
    case Obj:
        out += '{';
        if (n->obj.o) for (const auto& [k, v] : *n->obj.o) {
            out += sep; sep = ",";
            Quote(out, k); out += ':'; Write(out, v.n);
        }
        out += '}';
        break;
    }
}

// Returned for missing members and out-of-range indexes.
Value* Missing() {
    struct Sentinel {
        Value value{};
        ~Sentinel() { Destroy(value.n); }
    };
    thread_local Sentinel missing;
    return &missing.value;
}

// ---- Guest entry points. 'self' is the C++ this pointer. ----
#define F(ret, name) ret PS4_SYSV_ABI name

F(void, NoopThis)(void*) {}
F(s32, InitInitialize)(void*, const void*) { return 0; }
F(void, NotifyError)(void*, s32 error, u64 size, void*) { LOG_ERROR(Lib_Kernel, "sce::Json allocator error {} size {}", error, size); }
// Missing members yield a null Value; the guest callback is not invoked.
F(void, SetNullCallback)(void*, const void*, void*) {}

F(void, StringCtor)(String* self) { self->s = new std::string; }
F(void, StringCtorC)(String* self, const char* text) { self->s = new std::string(text ? text : ""); }
F(void, StringDtor)(String* self) { delete self->s; self->s = nullptr; }
F(const char*, StringCStr)(String* self) { return S(self).c_str(); }
F(u64, StringLength)(String* self) { return S(self).size(); }

F(void, ValueCtor)(Value* self) { self->n = new Node; }
F(void, ValueCtorBool)(Value* self, u8 x) { self->n = MakeBool(x != 0); }
F(void, ValueCtorLong)(Value* self, s64 x) { self->n = MakeInt(x); }
F(void, ValueCtorString)(Value* self, const String* x) {
    self->n = Make(Str);
    if (x->s) S(&self->n->str) = *x->s;
}
F(void, ValueCtorArray)(Value* self, const Array* x) { self->n = Make(Arr); CopyArray(&self->n->arr, x); }
F(void, ValueDtor)(Value* self) { Destroy(self->n); self->n = nullptr; }
F(Value*, ValueAssign)(Value* self, const Value* x) { Assign(self, Clone(x->n)); return self; }
F(void, SetType)(Value* self, u32 type) { Assign(self, Make(type <= Obj ? static_cast<Type>(type) : Null)); }
F(void, SetObject)(Value* self, const Object* x) { Node* n = Make(Obj); CopyObject(&n->obj, x); Assign(self, n); }
F(void, SetString)(Value* self, const String* x) {
    Node* n = Make(Str);
    if (x->s) S(&n->str) = *x->s;
    Assign(self, n);
}
F(void, SetBool)(Value* self, u8 x) { Assign(self, MakeBool(x != 0)); }
F(void, SetReal)(Value* self, double x) { Assign(self, MakeReal(x)); }
F(void, SetLong)(Value* self, s64 x) { Assign(self, MakeInt(x)); }
F(void, SetULong)(Value* self, u64 x) { Assign(self, MakeUInt(x)); }
F(void, ValueClear)(Value* self) { Assign(self, Make(Null)); }
F(s32, Serialize)(Value* self, String* out) {
    std::string text;
    Write(text, self->n);
    S(out) = std::move(text);
    return 0;
}
F(u32, GetType)(Value* self) { return N(self).type; }
// These return references in the real library (verified at the game's call sites).
F(const bool*, GetBoolean)(Value* self) { return &N(self).b; }
F(const s64*, GetInteger)(Value* self) { return &N(self).i; }
F(const u64*, GetUInteger)(Value* self) { return &N(self).u; }
F(const String*, GetString)(Value* self) { String* s = &N(self).str; S(s); return s; }
F(const Array*, GetArray)(Value* self) { Array* a = &N(self).arr; A(a); return a; }
F(const Object*, GetObject_)(Value* self) { Object* o = &N(self).obj; O(o); return o; }
F(Value*, IndexKey)(Value* self, const char* key) {
    Node& n = N(self);
    if (n.type != Obj || !key) return Missing();
    auto it = O(&n.obj).find(key);
    return it == O(&n.obj).end() ? Missing() : &it->second;
}
F(Value*, IndexPos)(Value* self, u64 pos) {
    Node& n = N(self);
    if (n.type != Arr || pos >= A(&n.arr).size()) return Missing();
    return A(&n.arr)[pos];
}

F(void, ArrayCtor)(Array* self) { self->a = new std::vector<Value*>; }
F(void, ArrayCopyCtor)(Array* self, const Array* x) { self->a = new std::vector<Value*>; CopyArray(self, x); }
F(void, ArrayDtor)(Array* self) { FreeArray(self); }
F(Array*, ArrayAssign)(Array* self, const Array* x) {
    Array tmp{};
    CopyArray(&tmp, x);
    FreeArray(self);
    self->a = tmp.a;
    return self;
}
F(void, ArrayPush)(Array* self, const Value* x) { A(self).push_back(new Value{Clone(x->n)}); }
F(u64, ArraySize)(Array* self) { return A(self).size(); }
// Iterators are returned through a hidden first argument.
F(Iter*, ArrayBegin)(Iter* ret, Array* self) { ret->p = A(self).data(); return ret; }
F(Iter*, ArrayEnd)(Iter* ret, Array* self) { ret->p = A(self).data() + A(self).size(); return ret; }
F(void, IterDtor)(Iter*) {}
F(Iter*, IterPostInc)(Iter* ret, Iter* self, s32) { const Iter old = *self; ++self->p; *ret = old; return ret; }
F(Value*, IterDeref)(Iter* self) { return *self->p; }
F(bool, IterNotEqual)(Iter* self, const Iter* other) { return self->p != other->p; }

F(void, ObjectCtor)(Object* self) { self->o = new std::map<std::string, Value>; }
F(void, ObjectCopyCtor)(Object* self, const Object* x) { self->o = new std::map<std::string, Value>; CopyObject(self, x); }
F(void, ObjectDtor)(Object* self) { FreeObject(self); }
F(Value*, ObjectIndex)(Object* self, const String* key) {
    Value& v = O(self)[key->s ? *key->s : std::string{}];
    N(&v);
    return &v;
}

F(s32, ParseBuffer)(Value* out, const char* data, u64 size) {
    if (!out || !data || size > MaxInput) return ParseError;
    return ParseInto(out, data, size);
}
// The callback stores one character and returns 0, or non-zero at end of input.
F(s32, ParseCallback)(Value* out, s32 (PS4_SYSV_ABI* next)(char*, void*), void* user) {
    if (!out || !next) return ParseError;
    std::string text;
    char c{};
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
    if (!Core::GuestCpu::IsGuestFunctionAddress(reinterpret_cast<const void*>(next)) ||
        !Core::GuestCpu::PublishHostRange(&c, sizeof(c), true)) return ParseError;
    struct PublishedByte {
        char* ptr;
        ~PublishedByte() { (void)Core::GuestCpu::RevokeHostRange(ptr); }
    } published{&c};
    auto* linker = Common::Singleton<Core::Linker>::Instance();
    const std::array<u64, 2> args{reinterpret_cast<u64>(&c), reinterpret_cast<u64>(user)};
#endif
    for (;;) {
        c = 0;
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
        const auto result = linker->RunGuestFunction(reinterpret_cast<VAddr>(next), args);
        const auto* value = std::get_if<u64>(&result);
        if (!value) return ParseError;
        const s32 rc = static_cast<s32>(*value);
#else
        const s32 rc = next(&c, user);
#endif
        if (rc != 0 || c == '\0') break;
        if (text.size() == MaxInput) return ParseError;
        text += c;
    }
    return ParseInto(out, text.data(), text.size());
}
#undef F
} // namespace

void RegisterLib(Core::Loader::SymbolsResolver* sym) {
    // A real firmware module, if the user supplies one, takes priority over this HLE.
    std::error_code ec;
    const auto dir = EmulatorSettings.GetSysModulesDir();
    const auto title = Common::ElfInfo::Instance().GameSerial();
    if (std::filesystem::exists(dir / "libSceJson2.sprx", ec) || ec ||
        std::filesystem::exists(dir / title / "libSceJson2.sprx", ec) || ec) return;
#define J(nid, fn) LIB_FUNCTION(nid, "libSceJson2", 1, "libSceJson", fn)
    J("-hJRce8wn1U", NoopThis); // _ZN3sce4Json12MemAllocatorC2Ev
    J("0lLK8+kDqmE", ValueCtorLong); // _ZN3sce4Json5ValueC1El
    J("4zrm6VrgIAw", ValueAssign); // _ZN3sce4Json5ValueaSERKS1_
    J("5AZPp99ogrc", IterNotEqual); // _ZNK3sce4Json5Array8iteratorneERKS2_
    J("5JmzZt8twAo", ObjectDtor); // _ZN3sce4Json6ObjectD1Ev
    J("5yHuiWXo2gg", SetBool); // _ZN3sce4Json5Value3setEb
    J("6l3Bv2gysNc", SetString); // _ZN3sce4Json5Value3setERKNS0_6StringE
    J("9KUZFjI1IxA", StringCtorC); // _ZN3sce4Json6StringC1EPKc
    J("9yLjn46Ypfs", IterDtor); // _ZN3sce4Json5Array8iteratorD1Ev
    J("BSmWDIkV4w4", SetReal); // _ZN3sce4Json5Value3setEd
    J("Cxwy7wHq4J0", InitInitialize); // _ZN3sce4Json11Initializer10initializeEPKNS0_13InitParameterE
    J("DIxvoy7Ngvk", GetInteger); // _ZNK3sce4Json5Value10getIntegerEv
    J("ERuf9y0DY84", ObjectIndex); // _ZN3sce4Json6ObjectixERKNS0_6StringE
    J("EUH+EmT-v9E", StringLength); // _ZNK3sce4Json6String6lengthEv
    J("FIjXN2TkuTs", ValueClear); // _ZN3sce4Json5Value5clearEv
    J("GEylwSsiGG8", IterPostInc); // _ZN3sce4Json5Array8iteratorppEi
    J("HJ8GpRT1aiw", ArrayDtor); // _ZN3sce4Json5ArrayD1Ev
    J("HwDt5lD9Bfo", IndexKey); // _ZNK3sce4Json5ValueixEPKc
    J("IKQimvG9Wqs", SetType); // _ZN3sce4Json5Value3setENS0_9ValueTypeE
    J("IlsmvBtMkak", GetObject_); // _ZNK3sce4Json5Value9getObjectEv
    J("JP-PtKMiI1E", ArrayCtor); // _ZN3sce4Json5ArrayC1Ev
    J("L1KAkYWml-M", StringCStr); // _ZNK3sce4Json6String5c_strEv
    J("OJPTonqdg0I", ObjectCtor); // _ZN3sce4Json6ObjectC1Ev
    J("ONT8As5R1ug", GetArray); // _ZNK3sce4Json5Value8getArrayEv
    J("OcAgPxcq5Vk", NoopThis); // _ZN3sce4Json12MemAllocatorD2Ev
    J("QxVVYhP-mvg", SetLong); // _ZN3sce4Json5Value3setEl
    J("R7FDWtcN6f8", Serialize); // _ZN3sce4Json5Value9serializeERNS0_6StringE
    J("RujUxbr3haM", NoopThis); // _ZN3sce4Json11InitializerD1Ev
    J("S5JxQnoGF3E", ParseBuffer); // _ZN3sce4Json6Parser5parseERNS0_5ValueEPKcm
    J("SHtAad20YYM", GetType); // _ZNK3sce4Json5Value7getTypeEv
    J("SIe1ZmW7e7s", SetULong); // _ZN3sce4Json5Value3setEm
    J("UeuWT+yNdCQ", ValueCtorBool); // _ZN3sce4Json5ValueC1Eb
    J("WTtYf+cNnXI", ValueDtor); // _ZN3sce4Json5ValueD1Ev
    J("WXF2ihRF+B8", ArrayEnd); // _ZNK3sce4Json5Array3endEv
    J("Xbl-LYVFNEE", SetNullCallback); // _ZN3sce4Json5Value21setNullAccessCallBackEPFRKS1_NS0_9ValueTypeEPS2_PvES6_
    J("XlWbvieLj2M", IndexPos); // _ZNK3sce4Json5ValueixEm
    J("a+W7HHlwpBs", ObjectCopyCtor); // _ZN3sce4Json6ObjectC1ERKS1_
    J("bI5AGFMydrA", ArrayCopyCtor); // _ZN3sce4Json5ArrayC1ERKS1_
    J("bcH5EnFE2xY", ArrayBegin); // _ZNK3sce4Json5Array5beginEv
    J("cG1VE2HMl6c", StringDtor); // _ZN3sce4Json6StringD1Ev
    J("cK6bYHf-Q5E", NoopThis); // _ZN3sce4Json11InitializerC1Ev
    J("dFCphqnd+a4", SetObject); // _ZN3sce4Json5Value3setERKNS0_6ObjectE
    J("epJ6x2LV0kU", GetString); // _ZNK3sce4Json5Value9getStringEv
    J("i-XwZjw0OOY", NotifyError); // _ZN3sce4Json12MemAllocator11notifyErrorEimPv
    J("iAIYn4oAWvI", IterDeref); // _ZNK3sce4Json5Array8iteratorptEv
    J("iZeYfOxtMRg", ValueCtorArray); // _ZN3sce4Json5ValueC1ERKNS0_5ArrayE
    J("itqj2YmuAa8", ParseCallback); // _ZN3sce4Json6Parser5parseERNS0_5ValueEPFiRcPvES5_
    J("qBMjqyBn3OM", ValueCtor); // _ZN3sce4Json5ValueC1Ev
    J("qSmqLXXCPas", StringCtor); // _ZN3sce4Json6StringC1Ev
    J("rQGJeNjOuUk", ArraySize); // _ZNK3sce4Json5Array4sizeEv
    J("sZIoMRGO+jk", ValueCtorString); // _ZN3sce4Json5ValueC1ERKNS0_6StringE
    J("sn4HNCtNRzY", GetUInteger); // _ZNK3sce4Json5Value11getUIntegerEv
    J("w5UbvPLGye0", ArrayAssign); // _ZN3sce4Json5ArrayaSERKS1_
    J("wcgr5mte7T8", IterDeref); // _ZNK3sce4Json5Array8iteratordeEv
    J("zQtLRTqceMY", ArrayPush); // _ZN3sce4Json5Array9push_backERKNS0_5ValueE
    J("zTwZdI8AZ5Y", GetBoolean); // _ZNK3sce4Json5Value10getBooleanEv
#undef J
}

} // namespace Libraries::Json2
