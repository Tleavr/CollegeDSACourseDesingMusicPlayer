#pragma once
#include <string>
#include <cstdio>

// Represents one song with its metadata.
struct Song {
    std::string title;
    std::string artist;
    std::string filePath;
    int durationInSeconds;

    // Default values let us create an empty song, for example Song().
    Song(const std::string& t = "",
        const std::string& a = "",
        const std::string& p = "",
        int d = 0)
        : title(t), artist(a), filePath(p), durationInSeconds(d) {
    }

    
};

// Builds a Song from a file path.
// Example: "C:\music\Artist - Title.mp3" gives title = "Title", artist = "Artist".
// If there is no " - " separator, the artist is "Unknown".
// Time complexity: O(L), where L = length of the path.
inline Song MakeSongFromPath(const std::string& path, int duration)
{
    // Keep only the file name (after the last / or \)
    size_t slash = path.find_last_of("/\\");
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);

    // Remove the extension (.mp3, .wav, ...)
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name = name.substr(0, dot);

    // Split "Artist - Title" into artist and title
    std::string artist = "Unknown";
    size_t dash = name.find(" - ");
    if (dash != std::string::npos) {
        artist = name.substr(0, dash);
        name = name.substr(dash + 3);
    }

    return Song(name, artist, path, duration);
}