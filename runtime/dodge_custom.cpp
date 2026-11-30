// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
#include "dodge_custom.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace spelunk::dodge::custom {

namespace {
    // ---- A small JSON reader (what pattern files need: objects, arrays, strings, numbers, true/false/null) ----
    struct Json {
        enum Kind { kNull, kBool, kNumber, kString, kArray, kObject } kind = kNull;
        double number = 0;
        bool flag = false;
        std::string text;
        std::vector<Json> items;
        struct Field; // (a name and its value: defined below, where Json is whole; a pair of Json in Json is not)
        std::vector<Field> fields;
        const Json *operator[](const char *name) const;
    };
    struct Json::Field {
        std::string key;
        Json value;
    };
    const Json *Json::operator[](const char *name) const {
        for (const auto &[key, value] : fields) {
            if (key == name) {
                return &value;
            }
        }
        return nullptr;
    }
    struct JsonReader {
        const std::string &s;
        size_t at = 0;
        std::string why;
        int depth = 0;
        void Space() {
            while (at < s.size() && isspace(static_cast<unsigned char>(s[at]))) {
                at++;
            }
        }
        bool Fail(const char *what) {
            if (why.empty()) {
                why = std::string(what) + " (at character " + std::to_string(at) + ")";
            }
            return false;
        }
        bool String(std::string &out) {
            if (s[at] != '"') {
                return Fail("a string was wanted");
            }
            at++;
            while (at < s.size() && s[at] != '"') {
                char ch = s[at++];
                if (ch == '\\' && at < s.size()) {
                    const char e = s[at++];
                    switch (e) {
                    case 'n': ch = '\n'; break;
                    case 't': ch = '\t'; break;
                    case 'r': ch = '\r'; break;
                    case 'b': ch = '\b'; break;
                    case 'f': ch = '\f'; break;
                    case 'u': {
                        if (at + 4 > s.size()) {
                            return Fail("a \\u too short");
                        }
                        const unsigned code = static_cast<unsigned>(strtoul(s.substr(at, 4).c_str(), nullptr, 16));
                        at += 4;
                        // (as UTF-8; names only, so surrogate pairs are left as they come)
                        if (code < 0x80) {
                            out += static_cast<char>(code);
                        } else if (code < 0x800) {
                            out += static_cast<char>(0xC0 | (code >> 6));
                            out += static_cast<char>(0x80 | (code & 0x3F));
                        } else {
                            out += static_cast<char>(0xE0 | (code >> 12));
                            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                            out += static_cast<char>(0x80 | (code & 0x3F));
                        }
                        continue;
                    }
                    default: ch = e; break;
                    }
                }
                out += ch;
            }
            if (at >= s.size()) {
                return Fail("a string without its end");
            }
            at++;
            return true;
        }
        bool Value(Json &v) {
            Space();
            if (at >= s.size()) {
                return Fail("the file ends too soon");
            }
            if (++depth > 32) {
                return Fail("too deep");
            }
            const char ch = s[at];
            bool ok = true;
            if (ch == '{') {
                v.kind = Json::kObject;
                at++;
                Space();
                if (at < s.size() && s[at] == '}') {
                    at++;
                } else {
                    while (ok) {
                        Space();
                        std::string key;
                        if (at >= s.size() || !String(key)) {
                            return Fail("a name was wanted");
                        }
                        Space();
                        if (at >= s.size() || s[at++] != ':') {
                            return Fail("a : was wanted");
                        }
                        Json item;
                        ok = Value(item);
                        v.fields.push_back({std::move(key), std::move(item)});
                        Space();
                        if (at < s.size() && s[at] == ',') {
                            at++;
                            continue;
                        }
                        if (at < s.size() && s[at] == '}') {
                            at++;
                            break;
                        }
                        return Fail("a , or } was wanted");
                    }
                }
            } else if (ch == '[') {
                v.kind = Json::kArray;
                at++;
                Space();
                if (at < s.size() && s[at] == ']') {
                    at++;
                } else {
                    while (ok) {
                        Json item;
                        ok = Value(item);
                        v.items.push_back(std::move(item));
                        Space();
                        if (at < s.size() && s[at] == ',') {
                            at++;
                            continue;
                        }
                        if (at < s.size() && s[at] == ']') {
                            at++;
                            break;
                        }
                        return Fail("a , or ] was wanted");
                    }
                }
            } else if (ch == '"') {
                v.kind = Json::kString;
                ok = String(v.text);
            } else if (s.compare(at, 4, "true") == 0 || s.compare(at, 5, "false") == 0) {
                v.kind = Json::kBool;
                v.flag = s[at] == 't';
                at += v.flag ? 4 : 5;
            } else if (s.compare(at, 4, "null") == 0) {
                at += 4;
            } else {
                char *end = nullptr;
                v.kind = Json::kNumber;
                v.number = strtod(s.c_str() + at, &end);
                if (end == s.c_str() + at) {
                    return Fail("something unreadable");
                }
                at = static_cast<size_t>(end - s.c_str());
            }
            depth--;
            return ok;
        }
    };

    // ---- Numbers: a number, or an expression (engine.js `compile`: the same words, integer arithmetic, 32 bits) ----
    struct Vars {
        int n = 0, c = 0, t = 0, life = 100;
        std::function<uint32_t()> random;
    };
    struct Expr {
        enum Op { kConst, kVar, kNeg, kAdd, kSub, kMul, kDiv, kMod, kMin, kMax, kAbs, kRnd, kTri } op = kConst;
        int value = 0; // kConst: the number; kVar: 0 n, 1 c, 2 t, 3 life
        int a = -1, b = -1;
    };
    struct Number {
        std::vector<Expr> nodes;
        int root = 0;
    };
    int32_t Wrap(int64_t v) {
        return static_cast<int32_t>(static_cast<uint32_t>(v));
    }
    int Tri(int x, int w) {
        if (w <= 0) {
            return 0;
        }
        const int64_t period = 4 * static_cast<int64_t>(w);
        const int64_t p = ((x % period) + period) % period;
        return static_cast<int>(p <= 2 * w ? p - w : 3 * w - p);
    }
    int Eval(const Number &number, int at, Vars &v) {
        const Expr &e = number.nodes[static_cast<size_t>(at)];
        switch (e.op) {
        case Expr::kConst: return e.value;
        case Expr::kVar: return e.value == 0 ? v.n : e.value == 1 ? v.c : e.value == 2 ? v.t : v.life;
        case Expr::kNeg: return Wrap(-static_cast<int64_t>(Eval(number, e.a, v)));
        case Expr::kAdd: {
            const int l = Eval(number, e.a, v);
            return Wrap(static_cast<int64_t>(l) + Eval(number, e.b, v));
        }
        case Expr::kSub: {
            const int l = Eval(number, e.a, v);
            return Wrap(static_cast<int64_t>(l) - Eval(number, e.b, v));
        }
        case Expr::kMul: {
            const int l = Eval(number, e.a, v);
            return Wrap(static_cast<int64_t>(l) * Eval(number, e.b, v));
        }
        case Expr::kDiv:
        case Expr::kMod: {
            const int l = Eval(number, e.a, v), r = Eval(number, e.b, v);
            if (r == 0 || (l == INT_MIN && r == -1)) {
                return 0;
            }
            return e.op == Expr::kDiv ? l / r : l % r;
        }
        case Expr::kMin: {
            const int l = Eval(number, e.a, v);
            return std::min(l, Eval(number, e.b, v));
        }
        case Expr::kMax: {
            const int l = Eval(number, e.a, v);
            return std::max(l, Eval(number, e.b, v));
        }
        case Expr::kAbs: {
            const int l = Eval(number, e.a, v);
            return l < 0 ? Wrap(-static_cast<int64_t>(l)) : l;
        }
        case Expr::kRnd: {
            const int lo = Eval(number, e.a, v), hi = Eval(number, e.b, v);
            if (hi < lo) {
                return lo;
            }
            const uint32_t span = static_cast<uint32_t>(static_cast<int64_t>(hi) - lo + 1);
            return Wrap(static_cast<int64_t>(lo) + (span ? v.random() % span : v.random()));
        }
        case Expr::kTri: {
            const int x = Eval(number, e.a, v);
            return Tri(x, Eval(number, e.b, v));
        }
        }
        return 0;
    }
    int Eval(const Number &number, Vars &v) {
        return Eval(number, number.root, v);
    }
    struct ExprReader {
        std::vector<std::string> t;
        size_t at = 0;
        Number &out;
        std::string why;
        int Add(Expr e) {
            out.nodes.push_back(e);
            return static_cast<int>(out.nodes.size()) - 1;
        }
        bool Fail(const std::string &what) {
            if (why.empty()) {
                why = what;
            }
            return false;
        }
        const std::string &Peek() const {
            static const std::string none;
            return at < t.size() ? t[at] : none;
        }
        bool Primary(int &node) {
            if (at >= t.size()) {
                return Fail("ends too soon");
            }
            const std::string tok = t[at++];
            if (isdigit(static_cast<unsigned char>(tok[0]))) {
                node = Add({Expr::kConst, static_cast<int>(std::min<long long>(INT_MAX, atoll(tok.c_str())))});
                return true;
            }
            if (tok == "(") {
                if (!Sum(node)) {
                    return false;
                }
                return Peek() == ")" ? (at++, true) : Fail("a ( without its )");
            }
            if (tok == "-") {
                int a = 0;
                if (!Primary(a)) {
                    return false;
                }
                node = Add({Expr::kNeg, 0, a});
                return true;
            }
            static const std::map<std::string, std::pair<Expr::Op, int>> funcs = {
                {"min", {Expr::kMin, 2}}, {"max", {Expr::kMax, 2}}, {"abs", {Expr::kAbs, 1}}, {"rnd", {Expr::kRnd, 2}}, {"tri", {Expr::kTri, 2}}};
            if (auto f = funcs.find(tok); f != funcs.end()) {
                if (Peek() != "(") {
                    return Fail(tok + " needs (");
                }
                at++;
                int args[2] = {-1, -1}, count = 0;
                do {
                    if (count == 2) {
                        return Fail(tok + " takes " + std::to_string(f->second.second));
                    }
                    if (!Sum(args[count++])) {
                        return false;
                    }
                } while (Peek() == "," && (at++, true));
                if (Peek() != ")") {
                    return Fail(tok + " needs )");
                }
                at++;
                if (count != f->second.second) {
                    return Fail(tok + " takes " + std::to_string(f->second.second));
                }
                node = Add({f->second.first, 0, args[0], args[1]});
                return true;
            }
            static const std::map<std::string, int> vars = {{"n", 0}, {"c", 1}, {"t", 2}, {"life", 3}};
            if (auto v = vars.find(tok); v != vars.end()) {
                node = Add({Expr::kVar, v->second});
                return true;
            }
            return Fail("unknown word " + tok);
        }
        bool Product(int &node) {
            if (!Primary(node)) {
                return false;
            }
            while (Peek() == "*" || Peek() == "/" || Peek() == "%") {
                const char op = t[at++][0];
                int r = 0;
                if (!Primary(r)) {
                    return false;
                }
                node = Add({op == '*' ? Expr::kMul : op == '/' ? Expr::kDiv : Expr::kMod, 0, node, r});
            }
            return true;
        }
        bool Sum(int &node) {
            if (!Product(node)) {
                return false;
            }
            while (Peek() == "+" || Peek() == "-") {
                const char op = t[at++][0];
                int r = 0;
                if (!Product(r)) {
                    return false;
                }
                node = Add({op == '+' ? Expr::kAdd : Expr::kSub, 0, node, r});
            }
            return true;
        }
    };
    bool Compile(const Json *value, int otherwise, Number &out, std::string &why) {
        out = Number();
        if (!value || value->kind == Json::kNull) {
            out.nodes.push_back({Expr::kConst, otherwise});
            return true;
        }
        if (value->kind == Json::kNumber || value->kind == Json::kBool) {
            const double d = value->kind == Json::kBool ? (value->flag ? 1 : 0) : std::trunc(value->number);
            out.nodes.push_back({Expr::kConst, static_cast<int>(std::clamp(d, -2147483648.0, 2147483647.0))});
            return true;
        }
        if (value->kind != Json::kString) {
            why = "a number was wanted";
            return false;
        }
        ExprReader reader{{}, 0, out, {}};
        const std::string &s = value->text;
        for (size_t i = 0; i < s.size();) {
            const unsigned char ch = static_cast<unsigned char>(s[i]);
            if (isspace(ch)) {
                i++;
            } else if (isdigit(ch)) {
                size_t j = i;
                while (j < s.size() && isdigit(static_cast<unsigned char>(s[j]))) {
                    j++;
                }
                reader.t.push_back(s.substr(i, j - i));
                i = j;
            } else if (isalpha(ch) || ch == '_') {
                size_t j = i;
                while (j < s.size() && (isalnum(static_cast<unsigned char>(s[j])) || s[j] == '_')) {
                    j++;
                }
                reader.t.push_back(s.substr(i, j - i));
                i = j;
            } else if (strchr("-+*/%(),", ch)) {
                reader.t.push_back(std::string(1, static_cast<char>(ch)));
                i++;
            } else {
                why = "can't read: " + s;
                return false;
            }
        }
        if (!reader.Sum(out.root) || reader.at != reader.t.size()) {
            why = (reader.why.empty() ? std::string("left over") : reader.why) + ": " + s;
            return false;
        }
        return true;
    }

    uint32_t Mix(uint32_t n) {
        n = (n ^ 61) ^ (n >> 16);
        n *= 9;
        n ^= n >> 4;
        n *= 0x27D4EB2D;
        return n ^ (n >> 15);
    }

    // ---- The bullets' table and the kinds (engine.js: the same) ----
    int TableAt(int i, int which) {
        static const auto table = [] {
            std::vector<std::pair<int, int>> t;
            for (int k = 0; k <= 32; k++) {
                t.emplace_back(static_cast<int>(std::trunc(128 * std::cos(2 * M_PI * k / 256) + 1e-9)),
                               static_cast<int>(std::trunc(128 * std::sin(2 * M_PI * k / 256) + 1e-9)));
            }
            return t;
        }();
        return which ? table[static_cast<size_t>(i)].second : table[static_cast<size_t>(i)].first;
    }
    void Velocity(int s, int a, int &dx, int &dy) {
        a &= 0xFF;
        int i = a & 63;
        if (i > 32) {
            i = 64 - i;
        }
        const int x = (s * TableAt(i, 0)) >> 4, y = (s * TableAt(i, 1)) >> 4;
        switch (a >> 5) {
        case 0: dx = x; dy = y; break;
        case 1: dx = y; dy = x; break;
        case 2: dx = -y; dy = x; break;
        case 3: dx = -x; dy = y; break;
        case 4: dx = -x; dy = -y; break;
        case 5: dx = -y; dy = -x; break;
        case 6: dx = y; dy = -x; break;
        default: dx = x; dy = -y; break;
        }
    }
    int Sin256(int a) {
        int dx = 0, dy = 0;
        Velocity(16, a, dx, dy);
        return dy;
    }
    bool Usable(int kind) {
        return kind >= 0 && kind < 40 && kind != 13;
    }
} // namespace

int BaseSpeed(int kind) {
    switch (kind) {
    case 10: case 15: case 16: return 16;
    case 11: case 12: return 24;
    case 13: return 0;
    case 14: return 32;
    case 19: case 20: case 23: return 1;
    case 34: case 39: return 18;
    default: return 22;
    }
}
bool SelfMoving(int kind) {
    return kind == 10 || kind == 14 || kind == 15 || kind == 16 || kind == 19 || kind == 20 || kind == 23;
}

// ---- A pattern, read ----
enum Aim { kNoAim, kCoarse, kFineAim };
enum Twins { kNone, kSpeed, kThree, kPair };
struct Attack {
    int number = 0;
    std::vector<int> muzzles;
    Aim aim = kNoAim;
    bool fromEmitter = false, eachRound = false;
    int kind = 0;
    Twins twins = kNone;
    Number start, every, times, rest, angle, spin, sweep, sweepStep, track, random, randomStep, ways, spread, arms, layers, speedStep, speed;
};
struct Phase {
    int frames = 0, lifeBelow = 0;
    std::vector<Attack> attacks;
};
struct Muzzle {
    int x = 0, y = 0, radius = 0, turn = 0, phase = 0;
};
struct Pattern {
    std::string name;
    int life = 0, size = 32;
    int moveX = 0, moveXPeriod = 240, moveY = 0, moveYPeriod = 180;
    std::vector<Muzzle> muzzles;
    std::vector<Phase> phases;
    int attackCount = 0;
};

namespace {
    int Int(const Json *v, int otherwise) {
        if (!v || v->kind != Json::kNumber) {
            return otherwise;
        }
        return static_cast<int>(std::clamp(std::trunc(v->number), -2147483648.0, 2147483647.0));
    }
    std::string Text(const Json *v, const std::string &otherwise) {
        return v && v->kind == Json::kString ? v->text : otherwise;
    }
    std::string Short(std::string s, size_t most) {
        // (cut at a whole UTF-8 character)
        if (s.size() > most) {
            size_t at = most;
            while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) {
                at--;
            }
            s.resize(at);
        }
        return s;
    }
} // namespace

std::shared_ptr<const Pattern> Read(const std::string &text, std::string &why) {
    Json root;
    JsonReader reader{text, 0, {}, 0};
    if (!reader.Value(root)) {
        why = reader.why;
        return nullptr;
    }
    if (root.kind != Json::kObject || Text(root["format"], "") != kFormat) {
        why = std::string("not a ") + kFormat + " pattern";
        return nullptr;
    }
    auto p = std::make_shared<Pattern>();
    p->name = Short(Text(root["name"], "Untitled"), 40);
    p->life = std::clamp(Int(root["life"], 0), 0, 1000000);
    if (const Json *look = root["look"]) {
        p->size = std::clamp(Int((*look)["size"], 32), 8, 96);
    }
    if (const Json *move = root["move"]) {
        p->moveX = Int((*move)["x"], 0);
        p->moveXPeriod = Int((*move)["xPeriod"], 240);
        p->moveY = Int((*move)["y"], 0);
        p->moveYPeriod = Int((*move)["yPeriod"], 180);
    }
    if (const Json *muzzles = root["muzzles"]; muzzles && muzzles->kind == Json::kArray) {
        for (const Json &m : muzzles->items) {
            if (p->muzzles.size() < kMostMuzzles) {
                p->muzzles.push_back({Int(m["x"], 0), Int(m["y"], 0), Int(m["radius"], 0), Int(m["turn"], 0), Int(m["phase"], 0)});
            }
        }
    }
    if (p->muzzles.empty()) {
        p->muzzles.push_back({});
    }
    const Json *phases = root["phases"];
    if (!phases || phases->kind != Json::kArray || phases->items.empty()) {
        why = "a pattern needs a phase";
        return nullptr;
    }
    for (const Json &ph : phases->items) {
        if (p->phases.size() >= kMostPhases) {
            break;
        }
        Phase phase;
        phase.frames = std::max(0, Int(ph["frames"], 0));
        phase.lifeBelow = std::clamp(Int(ph["lifeBelow"], 0), 0, 100);
        if (const Json *attacks = ph["attacks"]; attacks && attacks->kind == Json::kArray) {
            for (const Json &at : attacks->items) {
                if (phase.attacks.size() >= kMostAttacks) {
                    break;
                }
                Attack a;
                a.number = p->attackCount++;
                if (const Json *m = at["muzzles"]) {
                    auto add = [&](const Json &one) {
                        const int i = Int(&one, -1);
                        if (i >= 0 && i < static_cast<int>(p->muzzles.size())) {
                            a.muzzles.push_back(i);
                        }
                    };
                    if (m->kind == Json::kArray) {
                        for (const Json &one : m->items) {
                            add(one);
                        }
                    } else {
                        add(*m);
                    }
                }
                if (a.muzzles.empty()) {
                    a.muzzles.push_back(0);
                }
                const std::string aim = Text(at["aim"], "none");
                a.aim = aim == "coarse" ? kCoarse : aim == "fine" ? kFineAim : kNoAim;
                a.fromEmitter = Text(at["aimFrom"], "muzzle") == "emitter";
                a.eachRound = Text(at["aimWhen"], "volley") == "round";
                const int kind = Int(at["kind"], 0);
                a.kind = Usable(kind) ? kind : 0;
                const std::string twins = Text(at["twins"], "none");
                a.twins = twins == "speed" ? kSpeed : twins == "three" ? kThree : twins == "pair" ? kPair : kNone;
                // (the defaults: engine.js ATTACK_DEFAULTS)
                const std::pair<const char *, std::pair<Number *, int>> numbers[] = {
                    {"start", {&a.start, 0}},         {"every", {&a.every, 8}},     {"times", {&a.times, 0}},   {"rest", {&a.rest, 0}},
                    {"angle", {&a.angle, 128}},       {"spin", {&a.spin, 0}},       {"sweep", {&a.sweep, 0}},   {"sweepStep", {&a.sweepStep, 1}},
                    {"track", {&a.track, 0}},         {"random", {&a.random, 0}},   {"randomStep", {&a.randomStep, 1}},
                    {"ways", {&a.ways, 1}},           {"spread", {&a.spread, 8}},   {"arms", {&a.arms, 1}},     {"layers", {&a.layers, 1}},
                    {"speedStep", {&a.speedStep, 4}}, {"speed", {&a.speed, 16}},
                };
                for (const auto &[name, target] : numbers) {
                    std::string bad;
                    if (!Compile(at[name], target.second, *target.first, bad)) {
                        why = std::string(name) + ": " + bad;
                        return nullptr;
                    }
                }
                phase.attacks.push_back(std::move(a));
            }
        }
        p->phases.push_back(std::move(phase));
    }
    return p;
}

namespace {
#include "dodge_examples.inc" // (tools/dodge/examples/*.json, made by CMakeLists.txt: kExamples, {name, text})
}

std::vector<std::shared_ptr<const Pattern>> ReadFolder(const std::string &folder, std::vector<std::string> &problems) {
    std::vector<std::shared_ptr<const Pattern>> out;
    std::error_code error;
    // (a folder not there yet is made, with the example patterns in it to begin from)
    if (!folder.empty() && !std::filesystem::exists(folder, error) && std::filesystem::create_directories(folder, error)) {
        for (const auto &[name, text] : kExamples) {
            std::ofstream(std::filesystem::path(folder) / name, std::ios::binary) << text;
        }
    }
    std::vector<std::filesystem::path> files;
    for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
        if (entry.is_regular_file(error) && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const auto &path : files) {
        std::ifstream in(path, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        std::string why;
        if (auto p = Read(text.str(), why)) {
            out.push_back(std::move(p));
        } else {
            problems.push_back(path.filename().string() + ": " + why);
        }
    }
    return out;
}

std::string NameOf(const Pattern &p) {
    return p.name;
}
int LifeOf(const Pattern &p) {
    return p.life;
}
int SizeOf(const Pattern &p) {
    return p.size;
}

// ---- The state, in the Memory (big-endian). Place 0: the pattern's; then each attack's, three to a place ----
namespace {
    enum : uint32_t {
        kT = 0,       // long: frames since the phase began
        kPhaseAt = 4, // byte
        kDamage = 6,  // long: damage taken (of the pattern's life)
        kBeatenAt = 10, // word
        kAttackBytes = 8, // an attack's: next (word), n (word), c (word), track (byte), round's aim (byte)
    };
    struct State {
        const Memory &m;
        uint32_t Get(uint32_t place, uint32_t at, int bytes) const {
            uint32_t v = 0;
            for (int i = 0; i < bytes; i++) {
                v = v << 8 | m.read(m.context, place, at + static_cast<uint32_t>(i));
            }
            return v;
        }
        void Put(uint32_t place, uint32_t at, uint32_t v, int bytes) const {
            for (int i = 0; i < bytes; i++) {
                m.write(m.context, place, at + static_cast<uint32_t>(i), static_cast<uint8_t>(v >> ((bytes - 1 - i) * 8)));
            }
        }
        uint32_t PlaceOf(int attack) const {
            return 1 + static_cast<uint32_t>(attack) / (m.bytes / kAttackBytes);
        }
        uint32_t AtOf(int attack) const {
            return static_cast<uint32_t>(attack) % (m.bytes / kAttackBytes) * kAttackBytes;
        }
        struct A {
            int next, n, c, track, roundAim;
        };
        A Attack(int i) const {
            const uint32_t p = PlaceOf(i), at = AtOf(i);
            return {static_cast<int>(Get(p, at, 2)), static_cast<int>(Get(p, at + 2, 2)), static_cast<int>(Get(p, at + 4, 2)),
                    static_cast<int>(Get(p, at + 6, 1)), static_cast<int>(Get(p, at + 7, 1))};
        }
        void SetAttack(int i, const A &a) const {
            const uint32_t p = PlaceOf(i), at = AtOf(i);
            Put(p, at, static_cast<uint32_t>(a.next) & 0xFFFF, 2);
            Put(p, at + 2, static_cast<uint32_t>(a.n) & 0xFFFF, 2);
            Put(p, at + 4, static_cast<uint32_t>(a.c) & 0xFFFF, 2);
            Put(p, at + 6, static_cast<uint32_t>(a.track) & 0xFF, 1);
            Put(p, at + 7, static_cast<uint32_t>(a.roundAim) & 0xFF, 1);
        }
    };
    void EmitterPlace(const Pattern &p, int t, int &x, int &y) {
        const int dx = p.moveX && p.moveXPeriod > 0 ? (p.moveX * Sin256(static_cast<int>(static_cast<int64_t>(t) * 256 / p.moveXPeriod))) >> 7 : 0;
        const int dy = p.moveY && p.moveYPeriod > 0 ? (p.moveY * Sin256(static_cast<int>(static_cast<int64_t>(t) * 256 / p.moveYPeriod))) >> 7 : 0;
        x = kEmitterX - dy * 64;
        y = kEmitterY + dx * 64;
    }
    void MuzzlePlace(const Pattern &p, int m, int t, int ex, int ey, int &x, int &y) {
        const Muzzle &mz = p.muzzles[static_cast<size_t>(m)];
        int dx = mz.x, dy = mz.y;
        if (mz.radius) {
            const int a = Wrap(mz.phase + Wrap(static_cast<int64_t>(mz.turn) * t) / 16);
            int vx = 0, vy = 0;
            Velocity(16, a, vx, vy);
            dx += (mz.radius * vy) >> 7;
            dy -= (mz.radius * vx) >> 7;
        }
        x = ex - dy * 64;
        y = ey + dx * 64;
    }
    int Life(const Pattern &p, int damage) {
        return p.life ? static_cast<int>(std::max<int64_t>(0, static_cast<int64_t>(p.life - std::min(p.life, damage)) * 100 / p.life)) : 100;
    }

    void Volley(const Pattern &p, const Attack &a, State::A &st, Vars &v, int t, int ex, int ey, const World &world) {
        // (in engine.js's order exactly: the random numbers are drawn in it)
        const int ways = std::clamp(Eval(a.ways, v), 1, 64), arms = std::clamp(Eval(a.arms, v), 1, 32), layers = std::clamp(Eval(a.layers, v), 1, 16);
        const int spread = Eval(a.spread, v), speedStep = Eval(a.speedStep, v), speed = Eval(a.speed, v);
        const int randomRange = std::max(0, Eval(a.random, v)), randomStep = std::max(1, Eval(a.randomStep, v));
        int fired = 0;
        for (int m : a.muzzles) {
            int mx = 0, my = 0;
            MuzzlePlace(p, m, t, ex, ey, mx, my);
            const int ax = a.fromEmitter ? ex : mx, ay = a.fromEmitter ? ey : my;
            int base = 0;
            if (a.aim != kNoAim) {
                const int now = world.aim(world.context, ax, ay, a.aim == kFineAim);
                const int track = Eval(a.track, v);
                if (track > 0) {
                    if (v.n == 0 && v.c == 0) {
                        st.track = now;
                    }
                    const int d = ((((now - st.track) & 0xFF) ^ 0x80) - 0x80);
                    st.track = (st.track + std::clamp(d, -track, track)) & 0xFF;
                    base = st.track;
                } else if (a.eachRound) {
                    if (v.n == 0) {
                        st.roundAim = now;
                    }
                    base = st.roundAim;
                } else {
                    base = now;
                }
            }
            const int angle = Eval(a.angle, v);
            const int spin = Eval(a.spin, v);
            const int sweepStep = Eval(a.sweepStep, v);
            const int sweep = Eval(a.sweep, v);
            base = Wrap(static_cast<int64_t>(base) + angle + Wrap(static_cast<int64_t>(spin) * v.n) + Tri(Wrap(static_cast<int64_t>(sweepStep) * v.n), sweep));
            if (randomRange) {
                const uint32_t choices = static_cast<uint32_t>(2 * static_cast<int64_t>(randomRange) / randomStep + 1);
                base = Wrap(static_cast<int64_t>(base) + static_cast<int64_t>(v.random() % choices) * randomStep - randomRange);
            }
            for (int arm = 0; arm < arms; arm++) {
                for (int way = 0; way < ways; way++) {
                    const int off = arm * 256 / arms + (((2 * way - (ways - 1)) * spread) >> 1);
                    for (int layer = 0; layer < layers; layer++) {
                        if (fired >= kMostVolley) {
                            return;
                        }
                        const int sp = std::clamp(speed + layer * speedStep, 1, 63);
                        const int ang = (base + off) & 0xFF;
                        auto shot = [&](int s, int an) {
                            world.fire(world.context, mx, my, a.kind, std::min(63, s), an & 0xFF);
                            fired++;
                        };
                        switch (a.twins) {
                        case kSpeed: shot(sp, ang); shot(sp + 6, ang); break;
                        case kThree: shot(sp, ang); shot(sp + 5, ang); shot(sp + 10, ang); break;
                        case kPair: shot(sp, ang - 8); shot(sp, ang + 8); break;
                        default: shot(sp, ang); break;
                        }
                    }
                }
            }
        }
    }
} // namespace

bool Fits(const Pattern &p, const Memory &memory) {
    return memory.bytes >= 16 && memory.count >= 1 + static_cast<uint32_t>(p.attackCount + memory.bytes / kAttackBytes - 1) / (memory.bytes / kAttackBytes);
}

void Begin(const Pattern &p, const Memory &memory) {
    const uint32_t places = 1 + static_cast<uint32_t>(p.attackCount + memory.bytes / kAttackBytes - 1) / (memory.bytes / kAttackBytes);
    for (uint32_t place = 0; place < std::min(places, memory.count); place++) {
        for (uint32_t at = 0; at < memory.bytes; at++) {
            memory.write(memory.context, place, at, 0);
        }
    }
}

void Step(const Pattern &p, const Memory &memory, const World &world, int damage) {
    if (!Fits(p, memory)) {
        return;
    }
    const State s{memory};
    int t = static_cast<int>(s.Get(0, kT, 4)), phase = static_cast<int>(s.Get(0, kPhaseAt, 1)) % static_cast<int>(p.phases.size());
    int taken = static_cast<int>(s.Get(0, kDamage, 4)), beaten = static_cast<int>(s.Get(0, kBeatenAt, 2));
    if (p.life) {
        taken = std::min(p.life, taken + std::max(0, damage));
    }
    auto reset = [&](const Phase &ph) {
        for (const Attack &a : ph.attacks) {
            State::A st = s.Attack(a.number);
            st.next = st.n = st.c = 0;
            s.SetAttack(a.number, st);
        }
    };
    // (engine.js `step`: the phase's end first, by time or by life, then being beaten)
    const int life = Life(p, taken);
    const Phase *ph = &p.phases[static_cast<size_t>(phase)];
    if ((ph->frames > 0 && t >= ph->frames) || (ph->lifeBelow > 0 && life < ph->lifeBelow)) {
        phase = (phase + 1) % static_cast<int>(p.phases.size());
        t = 0;
        ph = &p.phases[static_cast<size_t>(phase)];
        reset(*ph);
    }
    if (p.life && taken >= p.life) {
        beaten = std::min(beaten + 1, 0xFFFF);
        taken = 0;
        phase = 0;
        t = 0;
        for (const Phase &each : p.phases) {
            reset(each);
        }
        ph = &p.phases[0];
    }
    int ex = 0, ey = 0;
    EmitterPlace(p, t, ex, ey);
    for (const Attack &a : ph->attacks) {
        State::A st = s.Attack(a.number);
        uint32_t calls = 0;
        Vars v;
        v.n = st.n;
        v.c = st.c;
        v.t = t;
        v.life = life;
        const int number = a.number;
        const int frame = t;
        v.random = [&calls, number, frame] {
            return Mix((static_cast<uint32_t>(frame) * 0x9E3779B1u) ^ (static_cast<uint32_t>(number) << 24) ^ (++calls * 0x85EBCA6Bu));
        };
        if (t < Eval(a.start, v)) {
            continue;
        }
        if (st.next > 0) {
            st.next--;
            if (st.next > 0) {
                s.SetAttack(a.number, st);
                continue;
            }
        }
        Volley(p, a, st, v, t, ex, ey, world);
        const int times = Eval(a.times, v);
        st.n = (st.n + 1) & 0xFFFF;
        if (times > 0 && st.n >= times) {
            st.n = 0;
            st.c = (st.c + 1) & 0xFFFF;
            st.next = std::clamp(Eval(a.rest, v), 1, 0xFFFF);
        } else {
            v.n = st.n;
            st.next = std::clamp(Eval(a.every, v), 1, 0xFFFF);
        }
        s.SetAttack(a.number, st);
    }
    s.Put(0, kT, static_cast<uint32_t>(t + 1), 4);
    s.Put(0, kPhaseAt, static_cast<uint32_t>(phase), 1);
    s.Put(0, kDamage, static_cast<uint32_t>(taken), 4);
    s.Put(0, kBeatenAt, static_cast<uint32_t>(beaten), 2);
}

void EmitterAt(const Pattern &p, const Memory &memory, int &x, int &y) {
    EmitterPlace(p, static_cast<int>(State{memory}.Get(0, kT, 4)), x, y);
}
int LifeLeft(const Pattern &p, const Memory &memory) {
    return Life(p, static_cast<int>(State{memory}.Get(0, kDamage, 4)));
}
int Beaten(const Pattern &, const Memory &memory) {
    return static_cast<int>(State{memory}.Get(0, kBeatenAt, 2));
}
int PhaseOf(const Pattern &p, const Memory &memory) {
    return static_cast<int>(State{memory}.Get(0, kPhaseAt, 1)) % static_cast<int>(p.phases.size());
}

namespace {
    std::string g_folder;
}
void SetFolder(const std::string &folder) {
    g_folder = folder;
}
const std::string &Folder() {
    if (const char *env = getenv("SPELUNK_DODGE_PATTERNS")) {
        static const std::string from = env;
        return from;
    }
    return g_folder;
}

} // namespace spelunk::dodge::custom
