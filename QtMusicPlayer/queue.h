#pragma once
#include <cstddef>
#include <vector>
#include "song.h"

// Queue (FIFO: First In, First Out) implemented as a singly linked list.
// enqueue() adds at the tail, dequeue() removes from the head.
// Both are O(1) because we keep pointers to both ends of the list.
class Queue {
    struct Node {
        Song data;
        Node* next = nullptr;
        explicit Node(const Song& s) : data(s) {}
    };

    Node* head = nullptr;   // Front: the next song to be removed
    Node* tail = nullptr;   // Back: the most recently added song
    size_t count = 0;       // Kept in sync so size() is O(1)

public:
    Queue() = default;
    ~Queue() { clear(); }

    // Copying is forbidden: two objects would own the same nodes and delete them twice.
    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    // Adds a song at the back of the queue.
    // Time complexity: O(1)
    void enqueue(const Song& s) {
        Node* node = new Node(s);
        if (tail) tail->next = node;    // Link after the current last node
        else      head = node;          // Empty queue: the new node is also the front
        tail = node;
        ++count;
    }

    // Removes and returns the front song.
    // Precondition: the queue must not be empty (check with empty() first).
    // Time complexity: O(1)
    Song dequeue() {
        Node* old = head;
        Song result = old->data;
        head = old->next;
        if (!head) tail = nullptr;      // Queue became empty
        delete old;
        --count;
        return result;
    }

    // Returns the front song without removing it.
    // Precondition: the queue must not be empty.
    // Time complexity: O(1)
    const Song& front() const { return head->data; }

    // True if the queue has no songs.
    // Time complexity: O(1)
    bool empty() const { return head == nullptr; }

    // Number of songs in the queue.
    // Time complexity: O(1)
    size_t size() const { return count; }

    // Removes all songs by dequeuing them one by one, so every node is freed.
    // Time complexity: O(n)
    void clear() {
        while (!empty()) dequeue();
    }

    // Copies all songs into a vector, from front to back.
    // Used to display the queue and to save it to a file.
    // Time complexity: O(n)
    std::vector<Song> toVector() const {
        std::vector<Song> list;
        list.reserve(count);
        for (Node* cur = head; cur != nullptr; cur = cur->next) {
            list.push_back(cur->data);
        }
        return list;
    }
};