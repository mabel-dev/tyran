// Compare tyran with other regex engines from C++, with no Python in the loop.
//
//   ./build_cpp.sh                       # once: builds ./bench_cpp
//   ./bench_cpp [data/subjects.txt] [workloads.tsv] [repeat]
//
// Engines: tyran, RE2 (the copy vendored in opteryx-core), the Rust regex crate
// (when built with TYRAN_BENCH_RUST), PCRE2 with JIT (when built with
// TYRAN_BENCH_PCRE2) and std::regex. Every engine's results are
// checked against tyran's before it is timed; one that answers differently is
// reported as DIFFERS, with the first differing row, and gets no time. One that
// cannot express a pattern is reported as UNSUPPORTED.
//
// Time is the best of `repeat` runs over every row; MB/s is input bytes per second.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "re2/re2.h"
#include "tyran/compile.h"
#include "tyran/matcher.h"
#include "tyran/program.h"

#ifdef TYRAN_BENCH_RUST
// rust_regex/lib.rs
extern "C" {
struct Rx;
Rx* rx_new(const char* pattern, size_t len);
void rx_free(Rx* rx);
bool rx_is_match(const Rx* rx, const char* s, size_t n);
size_t rx_count(const Rx* rx, const char* s, size_t n);
const char* rx_replace(Rx* rx, const char* s, size_t n, const char* templ, size_t tlen, size_t* out_len);
bool rx_extract(Rx* rx, const char* s, size_t n, size_t* begin, size_t* size);
}
#endif

#ifdef TYRAN_BENCH_PCRE2
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#endif

namespace {

struct Workload {
    std::string name, op, pattern, templ;
};

// One result per row, normalised so engines can be compared: match -> "1"/"0",
// count -> the number, replace -> the output, extract -> the group or nullopt
// (no match, or the match did not use the group).
using Results = std::vector<std::optional<std::string>>;
using Rows = std::vector<std::string>;
using Run = std::function<void(const Rows&, Results*)>;

std::string read_file(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot read %s (run gen_data.py first)\n", path);
        std::exit(1);
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::vector<std::string> split(const std::string& text, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == sep) {
            out.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

// `\N` -> `$N`, `\\` -> `\`, `$` -> `$$`: the template in PCRE2 / ECMAScript form.
std::string dollar_template(const std::string& t) {
    std::string out;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size()) {
            char next = t[++i];
            if (next >= '0' && next <= '9') {
                out += '$';
            }
            out += next;
        } else if (t[i] == '$') {
            out += "$$";
        } else {
            out += t[i];
        }
    }
    return out;
}

// ── tyran ────────────────────────────────────────────────────────────────────

Run tyran_engine(const Workload& w) {
    std::string blob, error;
    std::string_view templ = w.templ;
    if (!tyran::compile(w.pattern, w.op == "replace" ? &templ : nullptr, blob, error)) {
        std::fprintf(stderr, "tyran refused %s: %s\n", w.pattern.c_str(), error.c_str());
        std::exit(1);
    }
    auto program = std::make_shared<tyran::Program>();
    if (!tyran::decode(reinterpret_cast<const uint8_t*>(blob.data()), blob.size(), *program, error)) {
        std::fprintf(stderr, "tyran blob: %s\n", error.c_str());
        std::exit(1);
    }
    auto matcher = std::make_shared<tyran::Matcher>(*program);
    std::string op = w.op;
    return [program, matcher, op](const Rows& rows, Results* out) {
        out->clear();
        for (const std::string& s : rows) {
            const auto* p = reinterpret_cast<const uint8_t*>(s.data());
            if (op == "match") {
                out->emplace_back(matcher->is_match(p, s.size()) ? "1" : "0");
            } else if (op == "count") {
                out->emplace_back(std::to_string(matcher->count(p, s.size())));
            } else if (op == "replace") {
                std::string r;
                out->emplace_back(matcher->replace_all(p, s.size(), r) ? std::move(r) : s);
            } else {
                size_t begin = 0, size = 0;
                if (matcher->extract(p, s.size(), 1, begin, size) && begin != tyran::kNoPosition) {
                    out->emplace_back(s.substr(begin, size));
                } else {
                    out->emplace_back(std::nullopt);
                }
            }
        }
    };
}

// ── RE2 ──────────────────────────────────────────────────────────────────────

Run re2_engine(const Workload& w) {
    RE2::Options options;
    options.set_encoding(RE2::Options::EncodingLatin1); // bytes, as tyran
    options.set_log_errors(false);
    auto re = std::make_shared<RE2>(w.pattern, options);
    if (!re->ok()) {
        return nullptr;
    }
    std::string op = w.op, templ = w.templ;
    return [re, op, templ](const Rows& rows, Results* out) {
        out->clear();
        re2::StringPiece group[2];
        for (const std::string& s : rows) {
            if (op == "match") {
                out->emplace_back(RE2::PartialMatch(s, *re) ? "1" : "0");
            } else if (op == "count") {
                size_t n = 0, pos = 0;
                while (pos <= s.size() && re->Match(s, pos, s.size(), RE2::UNANCHORED, group, 1)) {
                    ++n;
                    size_t end = group[0].data() - s.data() + group[0].size();
                    pos = group[0].empty() ? end + 1 : end;
                }
                out->emplace_back(std::to_string(n));
            } else if (op == "replace") {
                std::string r = s;
                RE2::GlobalReplace(&r, *re, templ);
                out->emplace_back(std::move(r));
            } else if (re->Match(s, 0, s.size(), RE2::UNANCHORED, group, 2) && group[1].data() != nullptr) {
                out->emplace_back(std::string(group[1].data(), group[1].size()));
            } else {
                out->emplace_back(std::nullopt);
            }
        }
    };
}

// ── Rust regex crate ─────────────────────────────────────────────────────────

#ifdef TYRAN_BENCH_RUST
// `\N` -> `${N}`, `\\` -> `\`, `$` -> `$$`: the template in the regex crate's form.
std::string rust_template(const std::string& t) {
    std::string out;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size()) {
            char next = t[++i];
            if (next >= '0' && next <= '9') {
                out += "${";
                out += next;
                out += '}';
            } else {
                out += next;
            }
        } else if (t[i] == '$') {
            out += "$$";
        } else {
            out += t[i];
        }
    }
    return out;
}

Run rust_engine(const Workload& w) {
    Rx* raw = rx_new(w.pattern.data(), w.pattern.size());
    if (raw == nullptr) {
        return nullptr;
    }
    std::shared_ptr<Rx> rx(raw, rx_free);
    std::string op = w.op, templ = rust_template(w.templ);
    return [rx, op, templ](const Rows& rows, Results* out) {
        out->clear();
        for (const std::string& s : rows) {
            if (op == "match") {
                out->emplace_back(rx_is_match(rx.get(), s.data(), s.size()) ? "1" : "0");
            } else if (op == "count") {
                out->emplace_back(std::to_string(rx_count(rx.get(), s.data(), s.size())));
            } else if (op == "replace") {
                size_t size = 0;
                const char* r = rx_replace(rx.get(), s.data(), s.size(), templ.data(), templ.size(), &size);
                out->emplace_back(std::string(r, size));
            } else {
                size_t begin = 0, size = 0;
                if (rx_extract(rx.get(), s.data(), s.size(), &begin, &size)) {
                    out->emplace_back(s.substr(begin, size));
                } else {
                    out->emplace_back(std::nullopt);
                }
            }
        }
    };
}
#endif

// ── PCRE2 (JIT) ──────────────────────────────────────────────────────────────

#ifdef TYRAN_BENCH_PCRE2
Run pcre2_engine(const Workload& w) {
    int code = 0;
    PCRE2_SIZE offset = 0;
    pcre2_code* raw = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(w.pattern.data()), w.pattern.size(), 0,
                                    &code, &offset, nullptr);
    if (raw == nullptr) {
        return nullptr;
    }
    pcre2_jit_compile(raw, PCRE2_JIT_COMPLETE);
    std::shared_ptr<pcre2_code> re(raw, pcre2_code_free);
    std::shared_ptr<pcre2_match_data> md(pcre2_match_data_create_from_pattern(raw, nullptr),
                                         pcre2_match_data_free);
    std::string op = w.op, templ = dollar_template(w.templ);
    return [re, md, op, templ](const Rows& rows, Results* out) {
        out->clear();
        std::string buffer;
        for (const std::string& s : rows) {
            auto subject = reinterpret_cast<PCRE2_SPTR>(s.data());
            if (op == "match") {
                out->emplace_back(pcre2_match(re.get(), subject, s.size(), 0, 0, md.get(), nullptr) >= 0 ? "1" : "0");
            } else if (op == "count") {
                size_t n = 0, pos = 0;
                while (pos <= s.size() && pcre2_match(re.get(), subject, s.size(), pos, 0, md.get(), nullptr) >= 0) {
                    PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md.get());
                    ++n;
                    pos = ov[1] == ov[0] ? ov[1] + 1 : ov[1];
                }
                out->emplace_back(std::to_string(n));
            } else if (op == "replace") {
                buffer.resize(s.size() * 4 + 64);
                PCRE2_SIZE size = buffer.size();
                int rc = pcre2_substitute(re.get(), subject, s.size(), 0, PCRE2_SUBSTITUTE_GLOBAL, md.get(), nullptr,
                                          reinterpret_cast<PCRE2_SPTR>(templ.data()), templ.size(),
                                          reinterpret_cast<PCRE2_UCHAR*>(buffer.data()), &size);
                if (rc < 0) {
                    std::fprintf(stderr, "pcre2_substitute failed: %d\n", rc);
                    std::exit(1);
                }
                out->emplace_back(buffer.substr(0, size));
            } else if (pcre2_match(re.get(), subject, s.size(), 0, 0, md.get(), nullptr) >= 2) {
                PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md.get());
                out->emplace_back(s.substr(ov[2], ov[3] - ov[2]));
            } else {
                out->emplace_back(std::nullopt);
            }
        }
    };
}
#endif

// ── std::regex ───────────────────────────────────────────────────────────────

Run std_engine(const Workload& w) {
    // ECMAScript has no inline flags or named groups: map the leading (?i) to
    // icase and drop group names. Anything else it cannot express is UNSUPPORTED.
    std::string pattern = w.pattern;
    auto flags = std::regex::ECMAScript | std::regex::optimize;
    if (pattern.rfind("(?i)", 0) == 0) {
        pattern = pattern.substr(4);
        flags |= std::regex::icase;
    }
    for (size_t at; (at = pattern.find("(?P<")) != std::string::npos;) {
        size_t close = pattern.find('>', at);
        pattern.erase(at + 1, close - at);
    }
    if (pattern.find("(?") != std::string::npos && pattern.find("(?:") == std::string::npos) {
        return nullptr;
    }
    auto re = std::make_shared<std::regex>(pattern, flags);
    std::string op = w.op, templ = dollar_template(w.templ);
    return [re, op, templ](const Rows& rows, Results* out) {
        out->clear();
        std::smatch m;
        for (const std::string& s : rows) {
            if (op == "match") {
                out->emplace_back(std::regex_search(s, *re) ? "1" : "0");
            } else if (op == "count") {
                auto n = std::distance(std::sregex_iterator(s.begin(), s.end(), *re), std::sregex_iterator());
                out->emplace_back(std::to_string(n));
            } else if (op == "replace") {
                out->emplace_back(std::regex_replace(s, *re, templ));
            } else if (std::regex_search(s, m, *re) && m[1].matched) {
                out->emplace_back(m[1].str());
            } else {
                out->emplace_back(std::nullopt);
            }
        }
    };
}

double best_of(const Run& run, const Rows& rows, int repeat) {
    Results scratch;
    double best = 1e300;
    for (int i = 0; i < repeat; ++i) {
        auto start = std::chrono::steady_clock::now();
        run(rows, &scratch);
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    return best;
}

} // namespace

int main(int argc, char** argv) {
    const char* data_path = argc > 1 ? argv[1] : "data/subjects.txt";
    const char* workload_path = argc > 2 ? argv[2] : "workloads.tsv";
    int repeat = argc > 3 ? std::atoi(argv[3]) : 5;

    Rows rows = split(read_file(data_path), '\n');
    if (!rows.empty() && rows.back().empty()) {
        rows.pop_back();
    }
    double megabytes = 0;
    for (const auto& r : rows) {
        megabytes += r.size();
    }
    megabytes /= 1e6;

    std::vector<Workload> workloads;
    for (const std::string& line : split(read_file(workload_path), '\n')) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        auto f = split(line, '\t');
        if (f.size() != 4) {
            std::fprintf(stderr, "bad workload line: %s\n", line.c_str());
            return 1;
        }
        workloads.push_back({f[0], f[1], f[3], f[2]}); // name, op, template, pattern
    }

    struct Engine {
        const char* name;
        std::function<Run(const Workload&)> build;
    };
    std::vector<Engine> engines = {
        {"tyran", tyran_engine},
        {"re2", re2_engine},
#ifdef TYRAN_BENCH_RUST
        {"rust-regex", rust_engine},
#endif
#ifdef TYRAN_BENCH_PCRE2
        {"pcre2-jit", pcre2_engine},
#endif
        {"std::regex", std_engine},
    };

    std::printf("%zu rows, %.1f MB, best of %d\n", rows.size(), megabytes, repeat);
#ifndef TYRAN_BENCH_RUST
    std::printf("rust-regex: not built (build_cpp.sh found no cargo)\n");
#endif
#ifndef TYRAN_BENCH_PCRE2
    std::printf("pcre2-jit: not built (build_cpp.sh found no libpcre2-8)\n");
#endif
    std::printf("\n%-14s %-8s", "workload", "op");
    for (const auto& e : engines) {
        std::printf("%18s", e.name);
    }
    std::printf("   (ms, MB/s)\n");

    for (const Workload& w : workloads) {
        Results expected;
        tyran_engine(w)(rows, &expected);
        std::printf("%-14s %-8s", w.name.c_str(), w.op.c_str());
        for (const auto& e : engines) {
            Run run = e.build(w);
            if (!run) {
                std::printf("%18s", "UNSUPPORTED");
                continue;
            }
            Results actual;
            run(rows, &actual);
            if (actual != expected) {
                size_t i = 0;
                while (actual[i] == expected[i]) {
                    ++i;
                }
                std::printf("%18s", "DIFFERS");
                std::fprintf(stderr, "\n  %s %s: row %zu [%s]: [%s] != tyran [%s]\n", e.name, w.name.c_str(), i,
                             rows[i].c_str(), actual[i] ? actual[i]->c_str() : "(none)",
                             expected[i] ? expected[i]->c_str() : "(none)");
                continue;
            }
            double seconds = best_of(run, rows, repeat);
            std::printf("%11.1f %6.0f", seconds * 1e3, megabytes / seconds);
        }
        std::printf("\n");
    }
    return 0;
}
