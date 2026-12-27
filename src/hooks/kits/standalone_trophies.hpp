// The trophies in the game (standalone_trophies.cpp, trophy_watch.hpp; plans trophies.md T3). Nothing happens without OT_TROPHIES.
#pragma once

#include <ctime>

namespace opentony::stats {
struct Visit;
}
namespace opentony::scores {
struct Record;
}

namespace opentony::kitdll {

namespace statscol {
class Collector;
}

void trophies_install(statscol::Collector& collector);           // the collector is there (standalone_stats.cpp): the files are read on a worker thread
void trophies_each_poll(const statscol::Collector& collector);   // every input poll, after the collector's
void trophies_run(const opentony::scores::Record& record);       // a line of the score file was written (standalone_scores.cpp)
// The program ends (standalone_stats.cpp and standalone_scores.cpp write their last lines): before those, and after them. The worker thread may be gone.
// `last`: the visit in play is over too, what the checks cost is said
void trophies_closing();
void trophies_flush(bool last);

// The next trophy to show, by its place in trophies::kRows, oldest first; false when there is none. On the game's own thread. Past play's are never among them
bool trophies_take(int& trophy);
int trophies_waiting();
bool trophies_as_messages();   // the video has no letters for a card: the game's messages say it

}  // namespace opentony::kitdll
