#pragma once
#include <cstddef>
#include <vector>
#include "song.h"

// Stack (LIFO: Last In, First Out).
// The last song pushed is the first one popped.
// Implemented with std::vector, where the back of the vector is the top of the stack.
class Stack {
    std::vector<Song> items;    // items.back() is the top

public:
    // Adds a song on top of the stack.
    // Time complexity: O(1) amortized (vector push_back)
    void push(const Song& s) { items.push_back(s); }

    // Removes and returns the top song.
    // The caller must make sure the stack is not empty before calling pop().
    // Time complexity: O(1)
    Song pop() {
        Song s = items.back();
        items.pop_back();
        return s;
    }

    // Returns the top song without removing it.
    // Time complexity: O(1)
    const Song& top() const { return items.back(); }

    // True if the stack has no songs.
    // Time complexity: O(1)
    bool empty() const { return items.empty(); }

    // Number of songs in the stack.
    // Time complexity: O(1)
    size_t size() const { return items.size(); }

    // Removes all songs.
    // Time complexity: O(n), because each Song object is destroyed.
    void clear() { items.clear(); }

    // Returns all songs from bottom to top.
    // Used when saving the history to a file.
    const std::vector<Song>& all() const { return items; }
};