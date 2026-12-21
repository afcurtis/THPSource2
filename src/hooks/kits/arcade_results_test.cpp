// Arcade Mode's results screen (arcade_results.hpp, plans ArcadeMode.md A6): placing on an empty board, a tie, a first run, a run below 20th, cheats, the slice,
// the gaps to the player's best and to #1, the initials entry, the free skate card.
#include "arcade_results.hpp"

#include <cstdio>

namespace {
int failures = 0;
#define CHECK(x)                                                                \
    do {                                                                        \
        if (!(x)) {                                                             \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #x); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

namespace sc = opentony::scores;

sc::Record run(sc::Mode mode, int level, const char* initials, std::int64_t score, std::size_t order) {
    sc::Record r = sc::make_record(mode, level, 0, initials, score, 0);
    r.order = order;
    return r;
}

sc::Record speed(int level, const char* initials, std::int64_t ms, std::size_t order) {
    sc::Record r = run(sc::Mode::SpeedRunCash, level, initials, 1000, order);
    r.time_ms = ms;
    return r;
}
}  // namespace

int main() {
    using namespace opentony::kitdll::arcade_results;

    // a board with no runs in the file: the 20 house rows; above them #1 of 21, first run, NEW #1 over the house, an entry
    {
        Input in;
        in.run = run(sc::Mode::Single, 3, "AFC", 50000, 0);
        in.mine = "AFC";
        const Screen s = build({}, in);
        CHECK(s.rank == 1 && s.of == 21);
        CHECK(s.status == "#1");
        CHECK(s.vs_best.text == "FIRST RUN HERE");
        CHECK(s.vs_first.text == "NEW #1  BY 30,000");
        CHECK(s.entry);
        CHECK(s.rows.size() == 5 && s.rows[0].you && s.rows[1].value == "20,000");
        CHECK(s.title == "SINGLE SESSION  NY CITY");
        CHECK(s.result == "50,000");
        CHECK(letters(s) == "AFC");
    }
    // a tie goes to the earlier run; a better run than my own: NEW BEST, the gaps
    {
        std::vector<sc::Record> file = {run(sc::Mode::Single, 3, "ZZZ", 90000, 0), run(sc::Mode::Single, 3, "AFC", 40000, 1),
                                        run(sc::Mode::Career, 3, "BOB", 60000, 2)};
        Input in;
        in.run = run(sc::Mode::Single, 3, "AFC", 60000, 0);
        in.mine = "AFC";
        const Screen s = build(file, in);
        CHECK(s.rank == 3 && s.of == 24);   // 90,000, BOB's 60,000 (earlier), mine, then the 20 house rows
        CHECK(s.status == "NEW BEST   #3");
        CHECK(s.status_tone == Tone::Good);
        CHECK(s.vs_best.text == "+20,000 OVER YOUR BEST");
        CHECK(s.vs_first.text == "30,000 TO #1  ZZZ");
        CHECK(s.rows.size() == 5 && s.rows[2].you && s.rows[1].initials == "BOB");
    }
    // below my best
    {
        std::vector<sc::Record> file = {run(sc::Mode::Single, 3, "AFC", 40000, 0)};
        Input in;
        in.run = run(sc::Mode::Single, 3, "AFC", 37000, 0);
        in.mine = "afc";
        const Screen s = build(file, in);
        CHECK(s.status == "#2");
        CHECK(s.vs_best.text == "-3,000 TO YOUR BEST" && s.vs_best.tone == Tone::Bad);
    }
    // a run below 20th: the top five, no entry; the slice keeps five rows round a middle run
    {
        std::vector<sc::Record> file;
        for (int k = 0; k < 30; ++k) {
            file.push_back(run(sc::Mode::Single, 0, "XYZ", 100000 - k * 1000, static_cast<std::size_t>(k)));
        }
        Input in;
        in.run = run(sc::Mode::Single, 0, "AFC", 1, 0);
        in.mine = "AFC";
        Screen s = build(file, in);
        CHECK(s.rank == 51 && s.of == 51 && !s.entry);   // 30 runs and the 20 house rows above it
        CHECK(s.rows.size() == 5 && s.rows[0].rank == 1 && !s.rows[4].you);
        in.run.score = 92500;   // between 8th and 9th
        s = build(file, in);
        CHECK(s.rank == 9 && s.entry);
        CHECK(s.rows.size() == 5 && s.rows[0].rank == 7 && s.rows[2].you);
        in.run.score = 85500;   // 16th: an entry (top 20 since 2026-12-20)
        s = build(file, in);
        CHECK(s.rank == 16 && s.entry);
        in.run.score = 79500;   // 22nd: no entry
        s = build(file, in);
        CHECK(s.rank == 22 && !s.entry);
    }
    // cheats: not recorded, no rank, no entry; the board's top shown
    {
        std::vector<sc::Record> file = {run(sc::Mode::Single, 3, "ZZZ", 90000, 0)};
        Input in;
        in.run = run(sc::Mode::Single, 3, "AFC", 99000, 0);
        in.cheat = true;
        in.recorded = false;
        const Screen s = build(file, in);
        CHECK(s.status == "CHEATS ON - NOT RECORDED" && s.status_tone == Tone::Bad);
        CHECK(s.rank == 0 && !s.entry && s.vs_best.text.empty());
        CHECK(s.rows.size() == 5 && s.rows[0].initials == "ZZZ" && !s.rows[0].you && !s.rows[4].you);
    }
    // house rows (2026-12-20): 20 a level on the Score and Combo boards, 20,000..1,000 and 10,000..500 on every level, retail's initials, the same every time,
    // never the player's; none on the speed run and competition boards
    {
        for (const int level : {0, 4, 13, 20}) {
            const std::vector<sc::Record> h = house_rows(level, sc::Board::Scores);
            const std::vector<sc::Record> c = house_rows(level, sc::Board::Combos);
            CHECK(h.size() == 20 && c.size() == 20);
            CHECK(h.front().score == 20000 && h.back().score == 1000 && c.front().score == 10000 && c.back().score == 500);
            CHECK(c.front().mode == sc::Mode::Combo && h.front().mode == sc::Mode::Single && h.front().house && h.front().level == level);
            for (std::size_t k = 0; k < h.size(); ++k) {
                CHECK(h[k].initials.size() == 3 && h[k].skater >= 0 && h[k].skater < 13);
                for (std::size_t j = 0; j < k; ++j) {
                    CHECK(h[j].initials != h[k].initials);
                }
            }
            CHECK(house_rows(level, sc::Board::Scores)[7].initials == h[7].initials);
        }
        CHECK(house_rows(3, sc::Board::SpeedRunsCash).empty() && house_rows(3, sc::Board::Competitions).empty() && house_rows(3, sc::Board::SpeedRuns).empty());
        sc::Record h = house_rows(3, sc::Board::Scores).front();
        CHECK(!is_mine(h, h.initials));
        // a fresh level: 300 is under the house, no entry
        Input in;
        in.run = run(sc::Mode::Single, 4, "AFC", 300, 0);
        in.mine = "AFC";
        Screen s = build({}, in);
        CHECK(s.rank == 21 && s.of == 21 && !s.entry && s.status.empty());
        CHECK(s.rows.size() == 5 && s.rows[0].rank == 1 && s.vs_first.text == "700 TO #20  " + house_rows(4, sc::Board::Scores).back().initials);
        // between house rows: 5,500 is 16th of 21, an entry
        in.run.score = 5500;
        s = build({}, in);
        CHECK(s.rank == 16 && s.entry);
        // a tie with a house row goes to the house
        in.run.score = 5000;
        CHECK(build({}, in).rank == 17);
        // the person's Venice Beach (2026-12-20): 12 runs of theirs, 3,566 down to 250; 3,566 keeps its place among the house rows, a new 300 gets no entry and
        // their best is theirs, not a house row's
        std::vector<sc::Record> file;
        const std::int64_t mine[] = {611991, 250000, 90000, 40000, 25000, 8000, 3566, 3566, 300, 300, 300, 250};
        for (std::size_t k = 0; k < 12; ++k) {
            file.push_back(run(sc::Mode::Single, 4, "AFC", mine[k], k));
        }
        in.run.score = 300;
        s = build(file, in);
        CHECK(!s.entry && s.rank > 20 && s.vs_best.text == "-611,691 TO YOUR BEST");
        const BoardView v = board_view(file, 1, 4, 4, 13, "AFC");
        CHECK(v.rows[0].mine && v.rows[0].value == "611,991" && v.rows[4].mine && v.rows[5].value == "20,000" && !v.rows[5].mine);
        int above = 0;   // 3,566's place: 6 runs of theirs above and the house rows 20,000..4,000
        for (const sc::Record& r : board_runs(file, 4, sc::Board::Scores)) {
            if (r.score > 3566) {
                ++above;
            }
        }
        CHECK(above == 6 + 17);
        // the card's Combo board holds the house too
        Input card;
        card.card = true;
        card.run = run(sc::Mode::Combo, 4, "AFC", 300, 0);
        card.mine = "AFC";
        CHECK(!build({}, card).entry && build({}, card).rank == 21);
        card.run.score = 12000;
        CHECK(build({}, card).entry && build({}, card).rank == 1);
    }
    // a speed run compares times: lower is better
    {
        std::vector<sc::Record> file = {speed(4, "AFC", 200000, 0), speed(4, "ZZZ", 150000, 1)};
        Input in;
        in.run = speed(4, "AFC", 180000, 0);
        in.mine = "AFC";
        const Screen s = build(file, in);
        CHECK(s.title == "SPEED RUN  VENICE BEACH");
        CHECK(s.result == "3:00.00");
        CHECK(s.rank == 2 && s.status == "NEW BEST   #2");
        CHECK(s.vs_best.text == "-0:20.00 ON YOUR BEST");
        CHECK(s.vs_first.text == "0:30.00 TO #1  ZZZ");
    }
    // a competition: the judged total and the medal
    {
        Input in;
        in.run = run(sc::Mode::Competition, 2, "AFC", 5000, 0);
        in.run.judged = 1786;
        in.run.medal = "gold";
        const Screen s = build({}, in);
        CHECK(s.result == "178.6  GOLD");
        CHECK(s.rows.size() == 1 && s.rows[0].value == "178.6");
    }
    // the entry: up and down round A..Z and a space, left and right round the three
    {
        Input in;
        in.run = run(sc::Mode::Single, 3, "AZ", 100, 0);
        Screen s = build({}, in);
        CHECK(letters(s) == "AZ ");
        s.cursor = 1;
        letter_step(s, 1);
        CHECK(letters(s) == "A  ");
        letter_step(s, 1);
        CHECK(letters(s) == "AA ");
        cursor_step(s, -1);
        CHECK(s.cursor == 0);
        letter_step(s, -1);
        CHECK(letters(s) == " A ");
        cursor_step(s, -1);
        CHECK(s.cursor == 2);
        cursor_step(s, 1);
        CHECK(s.cursor == 0);
    }
    // the free skate card: the combo board, the time skated, gaps with new ones
    {
        std::vector<sc::Record> file = {run(sc::Mode::Combo, 3, "ZZZ", 20000, 0)};
        Input in;
        in.card = true;
        in.run = run(sc::Mode::Combo, 3, "AFC", 12400, 0);
        in.run.tricks = 8;
        in.mine = "AFC";
        in.highlights.valid = true;
        in.highlights.skated_ms = 252000;
        in.highlights.best_combo = 12400;
        in.highlights.longest_grind_ms = 4200;
        in.highlights.gaps = 5;
        in.highlights.new_gaps = 2;
        const Screen s = build(file, in);
        CHECK(s.title == "FREE SKATE  NY CITY");
        CHECK(s.result == "BEST COMBO 12,400  8 TRICKS");
        CHECK(s.rank == 2 && s.entry);
        CHECK(s.highlights.size() == 1 && s.highlights[0] == "SKATED 4:12   GRIND 4.2S   GAPS 5, 2 NEW");
        // no combo: nothing ranked
        in.run.score = 0;
        in.recorded = false;
        const Screen none = build(file, in);
        CHECK(none.result == "NO COMBO" && none.rank == 0 && !none.entry);
    }
    // the layout stays inside 512x240 and above the hint line
    {
        std::vector<sc::Record> file;
        for (int k = 0; k < 10; ++k) {
            file.push_back(run(sc::Mode::Single, 3, "XYZ", 100000 - k, static_cast<std::size_t>(k)));
        }
        Input in;
        in.run = run(sc::Mode::Single, 3, "AFC", 99995, 0);
        in.mine = "AFC";
        in.highlights.valid = true;
        in.highlights.best_combo = 5000;
        in.highlights.longest_grind_ms = 1000;
        const Screen s = build(file, in);
        for (const Text& t : lines(s)) {
            CHECK(t.text.find_first_of("()_") == std::string::npos);   // the chrome font has none of them
            CHECK(t.y >= 0x10 && t.y <= 0xd8);
            CHECK(t.x >= 0 && t.x <= 0x200);
        }
    }
    // A7 splits: the column round trip, an old file without it, goals in a different order, a fastest run with no splits
    {
        sc::Record r = speed(3, "AFC", 9000, 0);
        r.splits = {{2, 1500}, {0, 4000}, {9, 9000}};
        const std::string line = sc::format_line(r);
        CHECK(line.size() > 20 && line.substr(line.size() - 21) == "\t2:1500;0:4000;9:9000");
        const sc::File f = sc::parse_text(sc::header_text() + line + "\n");
        CHECK(f.records.size() == 1 && f.records[0].splits.size() == 3 && f.records[0].splits[1].goal == 0 && f.records[0].splits[1].ms == 4000);
        // an old column line (no splits column) and a line that ends at time_ms
        const sc::File old = sc::parse_text(std::string(sc::kMagic) +
                                            "\ndate\tmode\tlevel\tlevel_name\tskater\tskater_name\tinitials\tscore\ttime_ms\tjudged\tmedal\ttricks\n"
                                            "2026-11-20 18:02:10\tspeedrun_cash\t0\tHangar\t0\tTony Hawk\tAFC\t912400\t245320\n");
        CHECK(old.records.size() == 1 && old.records[0].splits.empty() && old.bad_lines == 0);
        // a bad entry is dropped, the line kept
        CHECK(sc::parse_splits("1:200;x:5;12:4;3:-1;1:900;4:700").size() == 2);
        CHECK(sc::splits_text({}).empty());
        // no splits: the line has none of the empty columns
        { const std::string plain = sc::format_line(speed(3, "AFC", 9000, 0)); CHECK(std::count(plain.begin(), plain.end(), '\t') == 10); }   // no splits column

        sc::Record best = speed(3, "AFC", 10000, 0);
        best.splits = {{0, 3000}, {2, 2000}, {9, 10000}};   // got in another order
        Input in;
        in.run = r;
        in.mine = "AFC";
        Screen s = build({best}, in);
        CHECK(s.splits.size() == 3);
        CHECK(s.splits[0].goal == 2 && s.splits[0].delta == "-0.50" && s.splits[0].tone == Tone::Good);
        CHECK(s.splits[1].goal == 0 && s.splits[1].delta == "+1.00" && s.splits[1].tone == Tone::Bad);
        CHECK(s.splits[2].delta == "-1.00");
        for (const Text& t : lines(s)) {
            CHECK(t.x >= 0 && t.x <= 0x200 && t.y <= 0xd8);
        }
        // the fastest run had no splits: times only
        s = build({speed(3, "AFC", 10000, 0)}, in);
        CHECK(s.splits.size() == 3 && s.splits[0].delta.empty() && s.splits[0].time == "0:01.50");
        // someone else's faster run is not "yours"
        sc::Record other = best;
        other.initials = "ZZZ";
        s = build({other}, in);
        CHECK(s.splits[0].delta.empty());
        CHECK(delta_text(70000, 1000) == "+1:09.00");

        // the entry: the letter under the cursor is white and grows, the other two are the row's orange; the key hint is on the bottom line
        s = build({}, in);
        CHECK(s.entry);
        s.cursor = 1;
        int grown = 0, hint = 0;
        for (const Text& t : lines(s)) {
            if (t.grow) {
                ++grown;
                CHECK(t.text == "F" && t.r == 0xff && t.g == 0xff && t.b == 0xff && !t.pulse);
            } else if (t.text == "A" || t.text == "C") {
                CHECK(t.r == 0xb6 && t.g == 0x84 && t.b == 0x24);
            }
            hint += t.text.rfind("UP DOWN", 0) == 0 ? 1 : 0;
        }
        CHECK(grown == 1 && hint == 1);
    }
    // a speed run ended before its last goal (2026-12-13): no rank, no entry, nothing recorded; worth a screen only when a goal beat your fastest run's same goal
    {
        sc::Record best = speed(3, "AFC", 10000, 0);
        best.splits = {{0, 3000}, {2, 2000}, {9, 10000}};
        Input in;
        in.run = speed(3, "AFC", 6000, 0);
        in.run.splits = {{2, 1500}, {0, 4000}};
        in.recorded = false;
        in.unfinished = true;
        in.goals_total = 10;
        in.mine = "AFC";
        Screen s = build({best}, in);
        CHECK(!s.entry && s.rank == 0 && s.result == "2 OF 10 GOALS" && s.status == "RUN ENDED - TIME NOT RECORDED");
        CHECK(beats_best(s) && s.vs_best.text == "1 GOAL FASTER THAN YOUR BEST" && s.vs_best.tone == Tone::Good && s.vs_first.text.empty());
        CHECK(s.rows.size() == 1 && !s.rows[0].you);   // the board as it is
        in.run.splits = {{2, 2500}, {0, 4000}};
        CHECK(!beats_best(build({best}, in)));
        CHECK(!beats_best(build({}, in)));               // nothing to beat: no screen
        in.run.splits = {{2, 1000}, {0, 2000}};
        CHECK(build({best}, in).vs_best.text == "2 GOALS FASTER THAN YOUR BEST");
    }
    // In-game High Scores (A8): an empty board, a level never played on that board, the top 10, your rows, your best below the ten
    {
        BoardView v = board_view({}, 2, 3, 2, 5, "AFC");
        CHECK(v.rows.empty() && v.title == "HIGH SCORES  SPEED RUN" && v.level == "NY CITY" && v.place == "3 OF 5" && v.label == "FASTEST TIMES");
        bool none = false;
        for (const Text& t : board_lines(v)) {
            none = none || t.text == "NO SCORE YET";
        }
        CHECK(none);
        std::vector<sc::Record> file;
        for (int k = 0; k < 12; ++k) {
            file.push_back(run(sc::Mode::Single, 3, k == 11 ? "AFC" : "ZZZ", 1000 * (20 - k), static_cast<std::size_t>(k)));
        }
        file.push_back(run(sc::Mode::Single, 4, "AFC", 999999, 12));   // another level
        file.push_back(speed(3, "AFC", 5000, 13));                     // another board
        v = board_view(file, 1, 3, 3, 13, "afc");
        CHECK(v.rows.size() == 10 && v.rows[0].value == "20,000" && v.rows[0].rank == 1 && !v.rows[0].mine);
        CHECK(v.footer == "YOUR BEST  9,000");            // #24: below the 20th, no place
        v = board_view(file, 1, 0, 0, 13, "AFC");                      // a level never played: the house's ten
        CHECK(v.rows.size() == 10 && v.rows[0].value == "20,000" && v.rows[9].value == "11,000" && !v.rows[0].mine && v.footer.empty());
        v = board_view(file, 2, 3, 2, 5, "AFC");
        CHECK(v.rows.size() == 1 && v.rows[0].mine && v.rows[0].value == "0:05.00" && v.footer.empty());
        const std::vector<Text> extended = board_lines(v, true);
        CHECK(static_cast<std::uint8_t>(extended[1].text[0]) == opentony::runtime::font_extensions::kLeftArrowCode);
        CHECK(static_cast<std::uint8_t>(extended[3].text[0]) == opentony::runtime::font_extensions::kRightArrowCode);
        CHECK(extended[4].text == "FASTEST TIMES   3/5");
        const std::vector<Text> retail = board_lines(v);
        CHECK(retail[1].text == "PREV" && retail[3].text == "NEXT");
        CHECK(extended_count_text("#2 OF 6  4 OF 10", true) == "#2/6  4/10");
        CHECK(extended_count_text("#2 OF 6", false) == "#2 OF 6");
    }
    {   // PROGRESS > LEVELS (2026-12-20): the loaded skater's medal after HIGHEST JUDGE SCORE, a CAREER GOALS row on a career level
        const std::vector<sc::Record> file;
        const BoardView v = summary_view(file, 3, 0, 13, "AFC", 3, "6 OF 10");
        CHECK(v.rows.size() == 5 && v.rows[3].medal == 3 && v.rows[0].medal == 0 && v.rows[4].label == "CAREER GOALS" && v.rows[4].value == "6 OF 10" && v.rows[4].mine);
        bool medal = false, slash = false;
        for (const Text& t : board_lines(v, true)) {
            medal = medal || (t.text == "HIGHEST JUDGE SCORE" && t.medal == 3);
            slash = slash || t.text == "6/10";
            CHECK(t.y < 0xe0);
        }
        CHECK(medal && slash);
        CHECK(summary_view(file, 3, 0, 13, "AFC").rows.size() == 4);
    }
    {   // the summary (2026-12-12): a level's best on each board, "---" where none
        std::vector<sc::Record> file{run(sc::Mode::Single, 3, "ZZZ", 20000, 0), run(sc::Mode::Single, 3, "AFC", 30000, 1), speed(3, "AFC", 5000, 2)};
        const BoardView v = summary_view(file, 3, 0, 13, "AFC");
        CHECK(v.title == "LEVELS" && v.rows.size() == 4 && v.rows[0].label == "HIGHEST SCORE" && v.rows[0].value == "30,000" && v.rows[0].mine);
        CHECK(v.rows[1].label == "HIGHEST COMBO" && v.rows[1].value == "10,000" && !v.rows[1].initials.empty() && !v.rows[1].mine);   // the house's
        CHECK(v.rows[2].label == "SPEED RUN" && v.rows[2].value == "0:05.00" && v.rows[3].label == "HIGHEST JUDGE SCORE" && v.rows[3].value == "---");
        bool label = false;
        for (const Text& t : board_lines(v)) {
            label = label || t.text == "HIGHEST JUDGE SCORE";
            CHECK(t.text != "NO SCORE YET");
        }
        CHECK(label);
    }
    {   // a CAREER run (A11): titled CAREER, its goals line and the level it opened, on the Single Session board
        Input in;
        in.run = run(sc::Mode::Career, 0, "TST", 25000, 0);
        in.career_got = 6;
        in.career_total = 10;
        in.career_new = 2;
        in.career_opened = 1;
        const Screen s = build({}, in);
        CHECK(s.title == "CAREER  THE HANGAR");
        CHECK(s.career.size() == 2 && s.career[0].text == "GOALS 6 OF 10  2 NEW" && s.career[1].text == "NEXT LEVEL OPEN  SCHOOL II");
        bool drawn = false;
        for (const Text& t : lines(s)) {
            drawn = drawn || t.text == "NEXT LEVEL OPEN  SCHOOL II";
        }
        CHECK(drawn);
        in.career_got = 10;
        in.career_new = 0;
        in.career_opened = -1;
        const Screen done = build({}, in);
        CHECK(done.career.size() == 1 && done.career[0].text == "GOALS 10 OF 10  COMPLETE");

        // a CAREER contest (ClassicCareer.md C3): no medal says what opens the next; a new medal with a purse or none (THPS1); the ladder's lines unchanged
        Input c;
        c.run = run(sc::Mode::Competition, 2, "TST", 60000, 0);
        c.comp_medal = 0;
        c.comp_career = true;
        c.comp_hint = "MEDAL OPENS NY CITY";
        const Screen none = build({}, c);
        CHECK(none.career.size() == 1 && none.career[0].text == "NO MEDAL  MEDAL OPENS NY CITY");
        c.comp_medal = c.comp_best = 3;
        c.comp_cash = 7000;
        c.comp_new = true;
        c.comp_hint.clear();
        c.comp_opened = 3;
        const Screen gold = build({}, c);
        CHECK(gold.career.size() == 2 && gold.career[0].text == "NEW BEST MEDAL  GOLD  +$7,000" && gold.career[1].text == "NEXT LEVEL OPEN  NY CITY");
        CHECK(gold.title == "CAREER  MARSEILLE");
        c.comp_cash = 0;
        c.comp_opened = -1;
        const Screen thps1 = build({}, c);
        CHECK(thps1.career.size() == 1 && thps1.career[0].text == "NEW BEST MEDAL  GOLD");
        c.comp_new = false;
        c.comp_medal = 2;
        CHECK(build({}, c).career[0].text == "YOUR BEST STAYS GOLD");
        c.comp_career = false;
        c.comp_medal = c.comp_best = 0;
        CHECK(build({}, c).career[0].text == "NO MEDAL  TOP 3 OPENS THE NEXT LEVEL");

        // four notes and the initials entry (a CAREER competition, 2026-12-19: the fourth sat on the key hint): every note clear of the hint and of the rows,
        // at least 0x0a apart; the hint's arrows with Extended font characters
        Screen four = s;
        four.entry = true;
        four.vs_best = {"FIRST RUN HERE", Tone::Plain};
        four.vs_first = {"FIRST ON THE BOARD", Tone::Good};
        for (int rows : {1, 5}) {
            four.rows.resize(static_cast<std::size_t>(rows));
            std::vector<std::int32_t> notes;
            std::int32_t hint_y = -1;
            std::string hint;
            for (const Text& t : lines(four, true)) {
                if (t.text == "FIRST RUN HERE" || t.text == "FIRST ON THE BOARD" || t.text.rfind("GOALS", 0) == 0 || t.text.rfind("NEXT LEVEL", 0) == 0) {
                    notes.push_back(t.y);
                } else if (t.text.find("LETTER") != std::string::npos) {
                    hint_y = t.y;
                    hint = t.text;
                }
            }
            CHECK(notes.size() == 4 && hint_y == 0xd8);
            CHECK(notes.front() >= 0x60 + rows * 0x0f && notes.back() + 0x0e <= hint_y);
            for (std::size_t k = 1; k < notes.size(); ++k) {
                CHECK(notes[k] - notes[k - 1] >= 0x0a);
            }
            namespace fx = opentony::runtime::font_extensions;
            CHECK(hint.size() > 4 && static_cast<std::uint8_t>(hint[0]) == fx::kUpArrowCode && static_cast<std::uint8_t>(hint[1]) == fx::kDownArrowCode);
            CHECK(hint.find(static_cast<char>(fx::kLeftArrowCode)) != std::string::npos);
        }
        // two notes keep their place
        std::vector<std::int32_t> two;
        four.career.clear();
        for (const Text& t : lines(four)) {
            if (t.text == "FIRST RUN HERE" || t.text == "FIRST ON THE BOARD") {
                two.push_back(t.y);
            }
        }
        CHECK(two.size() == 2 && two[0] == 0xb0 && two[1] == 0xbe);
    }
    if (failures == 0) {
        std::printf("arcade_results_test: all checks passed\n");
    }
    return failures == 0 ? 0 : 1;
}
