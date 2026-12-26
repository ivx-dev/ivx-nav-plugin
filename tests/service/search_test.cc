// The order of what is found: the near one before the far one of the same word, unless the far one is a town. On an invented
// index, made here with maps/search.py's tables.
#include "impl/Search.hh"

#include <sqlite3.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace system_navigation;

static int bad = 0;
static std::unique_ptr<Search> search;
static const Point Here{45.0, 25.0};
static void finds(const char* words, const std::string& expected) {
    std::string got;
    for (const auto& p : search->find({words, Here}, [] { return false; })) got += (got.empty() ? "" : "; ") + std::string(p.name) + " " + std::to_string(std::lround(length(Here, {p.latitude, p.longitude}) / 1000));
    if (got != expected) ++bad, std::fprintf(stderr, "FAIL %s: %s, and not %s\n", words, got.c_str(), expected.c_str());
}

int main() {
    const std::string folder = std::getenv("TEST_TMPDIR");
    sqlite3* db = nullptr;
    if (sqlite3_open((folder + "/search.sqlite").c_str(), &db) != SQLITE_OK) return 2;
    const auto run = [&](const std::string& sql) {
        char* why = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &why) != SQLITE_OK) std::fprintf(stderr, "%s: %s\n", sql.c_str(), why), std::exit(2);
    };
    run("create table p(id integer primary key, name text, kind int, class int, lat int, lon int, town int, cell int);"
        "create virtual table names using fts5(name, content='', detail=none, columnsize=0, prefix='2 3', tokenize=\"unicode61 remove_diacritics 2\");"
        "create table words(id integer primary key, word text, n int);"
        "create virtual table letters using fts5(word, content='', detail=none, columnsize=0, tokenize='trigram');"
        "create table kind(id integer primary key, label text); create table kind_word(word text primary key, kind int) without rowid;");
    int count = 0;
    const auto put = [&](const char* name, int cls, double north_km, int town) {
        const auto id = std::to_string(++count);
        run("insert into p values(" + id + ",'" + name + "',0," + std::to_string(cls) + "," + std::to_string(std::lround((45 + north_km / 111.2) * 1e5)) + ",2500000," + std::to_string(town) + ",null);"
            "insert into names(rowid, name) values(" + id + ",'" + fold(name) + "')");
    };
    enum { Town = 1, Village = 2, Thing = 5, Street = 6 };
    put("Nearby", Town, 1, 1);
    put("Farmouth", Town, 77, 2);
    put("Victoriei", Street, 77, 2);            // the word alone, far away
    put("Calea Victoriei", Street, 2, 1);
    put("Calea Victoriei", Street, 4, 1);       // another part of it in the same town
    put("Strada Farmouth", Street, 3, 1);
    put("Horea", Village, 57, 2);
    put("Horea", Thing, 1, 1);
    put("Market", Thing, 77, 2);
    put("Market Hall", Thing, 2, 1);
    sqlite3_close(db);
    search = bundleSearch(folder);

    finds("victoriei", "Calea Victoriei 2; Victoriei 77");
    finds("calea victoriei", "Calea Victoriei 2");
    finds("market", "Market Hall 2; Market 77");
    finds("horea", "Horea 1; Horea 57");
    finds("farmouth", "Farmouth 77; Strada Farmouth 3");   // a town is meant from afar
    if (!bad) std::puts("PASS SE-01 the near one before the far one of the same word, a street once in its town, a town from afar");
    return bad != 0;
}
