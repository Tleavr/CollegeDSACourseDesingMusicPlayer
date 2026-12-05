#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "song.h"
#include "stack.h"
#include "queue.h"

// Playlist manages two separate song collections:
//   1. songQueue : FIFO queue of songs waiting to be played (the "upcoming" list)
//   2. history   : LIFO stack of songs that were already played (play history)
// The currently playing song is stored separately in nowPlaying, and it is never
// in the history or the queue while it plays. It is shown in the player bar and as
// the first row of the table, but it is never counted in the queue statistics.
class Playlist {
    Queue songQueue;                // Waiting songs only (FIFO order)
    Stack history;                  // Finished or skipped songs (LIFO order)
    Song nowPlaying;                // The song currently loaded in the player
    bool hasNowPlaying = false;     // True when nowPlaying holds a valid song

    // Running total of durations of the songs in songQueue ONLY.
    // Keeping this as a running counter means we never have to loop over
    // the queue to compute the total duration.
    int queueTotalSeconds = 0;

    // Empties every collection. Used when loading a save file.
    void resetState() {
        songQueue.clear();
        history.clear();
        hasNowPlaying = false;
        queueTotalSeconds = 0;
    }

    // Replaces TAB and line breaks with spaces, so they cannot break the save format.
    static std::string cleanField(std::string s) {
        for (char& c : s) {
            if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        }
        return s;
    }

public:
    // Adds a song to the end of the waiting queue.
    // Time complexity: O(1)
    void addSong(const Song& s) {
        songQueue.enqueue(s);
        queueTotalSeconds += s.durationInSeconds;
    }

    // Moves the song at the front of the queue into the player.
    // The song that was playing before (if any) is pushed onto the history stack.
    // Time complexity: O(1)
    bool nextSong() {
        if (hasNowPlaying) history.push(nowPlaying);   // The previous song goes to history
        hasNowPlaying = false;

        if (songQueue.empty()) return false;

        nowPlaying = songQueue.dequeue();              // The song leaves the queue
        queueTotalSeconds -= nowPlaying.durationInSeconds;
        hasNowPlaying = true;
        return true;
    }

    // True if popHistory() would succeed (the history is not empty).
    // Time complexity: O(1)
    bool canPopHistory() const {
        return !history.empty();
    }

    // Takes the top song of the history (the most recent one) and puts it at the end of the queue.
    // Time complexity: O(1)
    bool popHistory() {
        if (history.empty()) return false;
        addSong(history.pop());         // addSong also updates queueTotalSeconds
        return true;
    }

    // Read-only access to the history stack (used for display).
    const Stack& getHistory() const { return history; }

    // Returns the next waiting song without removing it from the queue.
    // Returns a placeholder song titled "none" if the queue is empty.
    // Time complexity: O(1)
    Song peekNextSong() const {
        return songQueue.empty() ? Song("none", "none", "", 0) : songQueue.front();
    }

    bool hasNextSong() const { return !songQueue.empty(); }

    // Returns the song currently in the player, or a placeholder if none.
    Song getCurrentSong() const {
        return hasNowPlaying ? nowPlaying : Song("none", "none", "", 0);
    }

    bool hasCurrentSong() const { return hasNowPlaying; }

    // Returns a copy of all waiting songs in play order (front to back).
    // Used to fill the playlist table.
    // Time complexity: O(n), where n = number of songs in the queue.
    std::vector<Song> getAllQueueSongs() const {
        return songQueue.toVector();
    }

    // Clear Queue: removes every waiting song. The playing song and the history stay.
    // Time complexity: O(n), where n = queue size.
    void clearQueue() {
        songQueue.clear();
        queueTotalSeconds = 0;
    }

    // Clear History: removes every entry from the history. The queue and the playing song stay.
    // Time complexity: O(h), where h = history size.
    void clearHistory() {
        history.clear();
    }

    // Number of songs currently waiting in the queue (shown in the statistics label).
    // Time complexity: O(1)
    size_t getTotalQueueSongs() const { return songQueue.size(); }

    // Total duration of the waiting queue, in seconds (shown in the statistics label).
    // Time complexity: O(1), because the value is maintained as a running total.
    int getTotalQueueDuration() const { return queueTotalSeconds; }

    // True if no songs are waiting in the queue.
    bool isEmpty() const { return songQueue.empty(); }


    // ---------- Save / Load ----------
    // File format: one line per song, fields separated by TAB:
    //   path  TAB  title  TAB  artist  TAB  duration  TAB  flag
    // flag values:
    //   0 = in the waiting queue
    //   1 = currently playing
    //   2 = in the play history
    // TAB and line breaks inside a field are replaced with spaces (see cleanField).
    //
    // Time complexity: O(n + h) for writing n queue songs and h history songs.
    bool saveToFile(const std::string& path) const {
        std::ofstream out(path, std::ios::trunc);   // Overwrite the file
        if (!out) return false;

        auto writeLine = [&](const Song& s, int flag) {
            out << cleanField(s.filePath) << '\t'
                << cleanField(s.title) << '\t'
                << cleanField(s.artist) << '\t'
                << s.durationInSeconds << '\t'
                << flag << '\n';
            };

        // History is written from bottom to top so loading restores the same stack order.
        for (const Song& s : history.all()) writeLine(s, 2);

        if (hasNowPlaying) writeLine(nowPlaying, 1);

        for (const Song& s : getAllQueueSongs()) writeLine(s, 0);

        return true;
    }

    // Loads the playlist from a file written by saveToFile.
    // Time complexity: O(L) for L lines, plus a filesystem check per line.
    // Lines with missing data or with a file path that no longer exists are skipped.
    void loadFromFile(const std::string& path) {
        std::ifstream in(path);
        if (!in) return;                    // First run: no save file yet

        resetState();                       // Start from an empty state

        for (std::string line; std::getline(in, line); ) {
            // Split the line into 5 TAB-separated fields
            std::string f[5];
            std::stringstream ss(line);
            for (auto& field : f) std::getline(ss, field, '\t');

            // Skip corrupted lines (no duration) and files that were deleted
            if (f[3].empty() || !std::filesystem::exists(f[0])) continue;

            // Convert the duration text to an int, never allowing negative values
            Song s(f[1], f[2], f[0], std::max(0, std::atoi(f[3].c_str())));

            if (f[4] == "2") {
                // History line: push it back in the same order it was saved
                history.push(s);
            }
            else if (f[4] == "1" && !hasNowPlaying) {
                // Current song: restore it to the player, not to the queue
                nowPlaying = s;
                hasNowPlaying = true;
            }
            else {
                // Queue line (flag 0), or an old line without a flag
                addSong(s);
            }
        }
    }
};