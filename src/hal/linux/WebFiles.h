// The files of the memory card in the web page: list, download, upload. WebMk3 hands over each connection that asks for
// /files. A thread of its own works on one after the other, because a card can be slow and the screens must go on.
//
// Only the three folders of the card, only our own kinds of files, and nothing hidden. An upload is written under a hidden
// name and gets its own when it is whole and on the card. Nothing is deleted.
#pragma once
#include <pthread.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace monad {

struct WebFolders {
    std::string samples, projects, bundles;
    bool (*onCard)(const std::string& folder) = nullptr;  // if set and false, there is no card and nothing is written
};

// "SAMPLES/drums/kick.wav", percent-encoded, as a path on the card. Empty if it leads out of the folders or is hidden.
std::string WebFilePath(const WebFolders& folders, const std::string& encoded);
// If a file of this kind belongs into that folder.
bool WebFileAllowed(const std::string& encoded);

class WebFiles {
public:
    ~WebFiles() { Stop(); }

    bool Start(const WebFolders& folders);
    void Stop();  // gives up what it is doing, so that the card can be taken out

    // Takes over the socket. request: the head, checked for Host already. body: what came with it.
    void Take(int fd, std::string request, std::vector<uint8_t> body);

private:
    struct Connection {
        int fd;
        std::string request;
        std::vector<uint8_t> body;
    };
    static void* ThreadEntry(void* arg);
    void Run();
    void Serve(Connection& c);
    void SendList(int fd);
    void SendFile(int fd, const std::string& path);
    void Receive(Connection& c, const std::string& path, bool replace);
    void Answer(int fd, const char* status, const std::string& body, const char* type = "text/plain; charset=utf-8");
    bool Wait(int fd, short events);
    bool SendAll(int fd, const char* data, size_t size);

    WebFolders folders_;
    pthread_t thread_{};
    bool started_ = false;
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Connection> waiting_;
};

}  // namespace monad
