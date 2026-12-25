// Pure-POSIX RFC 6455 WebSocket + HTTP server backend for headless Maschine MK3 control.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <pthread.h>
#include <string>
#include <vector>

#include "hal/Lights.h"
#include "hal/linux/WebFiles.h"
#include "ui/Framebuffer.h"

namespace monad {

std::string WebSocketAcceptKey(const std::string& clientKey);

// A page from somewhere else must not play the instrument or read its files, although the browser that shows it can reach
// this server. So a browser has to ask for an address or a name of our own (Host), which keeps out a foreign name that
// was pointed at our address, and a WebSocket has to come from our own page (Origin). Programs send no Origin.
bool OwnHost(const std::string& host);
bool OwnOrigin(const std::string& origin, const std::string& host);

class WebMk3 final : public Mk3Backend {
public:
    explicit WebMk3(int port = 8080);
    ~WebMk3() override;

    WebMk3(const WebMk3&) = delete;
    WebMk3& operator=(const WebMk3&) = delete;

    bool Start(std::string& error);
    void Stop();
    // Shows the files of the card on /files, until StopFiles. Before Start.
    bool ServeFiles(const WebFolders& folders) { return files_.Start(folders); }
    void StopFiles() { files_.Stop(); }
    int BoundPort() const { return boundPort_.load(); }

    void SetStatus(float audioLoad, const char* audioDesc);

    bool ReadInput(InputEvent& event, int timeoutMs) override;
    bool Blit(int screen, const Rect& area, const uint16_t* pixels, int stride) override;
    void ShowPanel(const PanelState& state) override;

private:
    static constexpr int kMaxClients = 4;
    static constexpr size_t kMaxTxBytes = 1536u * 1024u;
    static constexpr size_t kMaxWsRxPayload = 4096u;
    static constexpr size_t kMaxHttpHeaderBytes = 16384u;

    struct Client {
        int fd = -1;
        bool isWs = false;
        bool needsFullSync = false;
        bool closeAfterTx = false;
        std::vector<uint8_t> rxBuf;
        std::deque<std::vector<uint8_t>> txQueue;
        size_t txOffset = 0;
        size_t txBytes = 0;
    };

    static void* ThreadEntry(void* arg);
    void ServerLoop();
    void Wake();
    void AcceptClients();
    void SyncReadyClients();
    void CloseClientLocked(Client& client);
    bool ProcessHttpLocked(Client& client);
    static void AnswerLocked(Client& client, const std::string& response);  // and close
    bool ProcessWsFramesLocked(Client& client, std::vector<InputEvent>& parsedEvents);
    void HandleTextCommandLocked(Client& client, const std::string& msg, std::vector<InputEvent>& parsedEvents);
    void PushInputBatch(const std::vector<InputEvent>& events);
    void BroadcastWsFrame(uint8_t opcode, const uint8_t* payload, size_t len);
    std::string BuildPanelJsonLocked() const;

    WebFiles files_;
    int requestedPort_;
    std::atomic<int> boundPort_{0};
    int listenFd_ = -1;
    int wakePipe_[2] = {-1, -1};
    pthread_t thread_{};
    bool threadStarted_ = false;
    std::atomic<bool> running_{false};

    std::mutex screenMutex_;
    Framebuffer screens_[2];
    PanelState panel_;
    PanelState lastSentPanel_;
    PanelLights lights_, lastSentLights_;
    bool hasSentPanel_ = false;
    float audioLoad_ = 0.0f;
    float lastSentLoad_ = -1.0f;
    std::string audioDesc_;
    std::string lastSentDesc_;
    float kbPerSec_ = 0.0f;
    float lastSentKbPerSec_ = -1.0f;
    size_t bytesInWindow_ = 0;
    std::chrono::steady_clock::time_point rateWindowStart_;
    std::chrono::steady_clock::time_point lastPanelSend_;

    std::mutex clientMutex_;
    Client clients_[kMaxClients];

    std::mutex inputMutex_;
    std::condition_variable inputReady_;
    std::deque<InputEvent> input_;
};

}  // namespace monad
