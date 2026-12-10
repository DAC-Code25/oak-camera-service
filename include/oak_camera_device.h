#pragma once
#include "oak_camera_control_mutex.h"

#include "oak_capture_source.h"
#include "oak_native_recorder.h"
#include "oak_media_settings.h"
#include <opencv2/opencv.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct OakCameraConfig {
    std::string bindAddress = "0.0.0.0";
    int port = 18080;
    int checkpointPort = 0;
    int previewWidth = 960;
    int previewHeight = 540;
    float previewFps = 15.0f;
    int jpegQuality = 70;
    bool optimizePreviewJpeg = true;
    int captureJpegQuality = 90;
    int recordingCrf = 23;
    bool lowLatencyProfile = true;
    int frameFreshnessMs = 1000;
    int noFrameTimeoutMs = 5000;
    int reconnectIntervalMs = 1000;
    int reconnectMaxIntervalMs = 10000;
    std::filesystem::path snapshotDir = "Capture";
    std::filesystem::path recordingDir = "Capture";
    std::string mjpegBoundary = "tenco-oak-boundary";
    OakMediaSettings media;
    std::filesystem::path settingsFile;
    std::shared_ptr<const OakSettingsDirectoryOps> settingsDirectoryOps;
    bool depthEnabled = true;
    int depthFps = 10;
    int depthJpegQuality = 65;
    int depthVisualMinMm = 300, depthVisualMaxMm = 10000;
};

struct OakDepthImage {
    std::uint64_t frameId = 0;
    std::int64_t capturedMonotonicMs = 0;
    int width = 0, height = 0;
    std::shared_ptr<const std::vector<std::uint8_t>> bytes;
};

struct OakStatus {
    bool success = true;
    std::string message = "ok";
    bool cameraConnected = false;
    bool recording = false;
    std::string path;
    std::string deviceId;
    int previewWidth = 0;
    int previewHeight = 0;
    float previewFps = 0.0f;
    int jpegQuality = 0;
    bool previewJpegOptimized = false;
    std::string snapshotDir;
    std::string recordingDir;
    std::string lastPhotoPath;
    std::string lastRecordingPath;
    std::string lastCaptureError;
    std::uint64_t reconnectCount = 0;
    std::uint64_t frameId = 0;
    std::int64_t lastFrameAgeMs = -1;
    std::uint64_t captureFrameId = 0;
    std::int64_t lastCaptureFrameAgeMs = -1;
    int captureHealthFps = 2;
    std::string sensorName;
    int nativeWidth = 0;
    int nativeHeight = 0;
    int captureJpegQuality = 0;
    int recordingCrf = 0;
    std::string recordingCodec = "h264";
    std::string recordingContainer = "mp4";
    int recordingDisplayRotation = 0;
    std::string recordingEncoder = "host_libx264";
    std::int64_t lastNativeFrameAgeMs = -1;
    std::uint64_t nativeFrameId = 0;
    std::uint64_t recordingFrames = 0;
    std::uint64_t recordingDroppedFrames = 0;
    std::string lastRecordingError;
    double recordingActualFps = 0;
};

class OakCameraDevice {
  public:
    explicit OakCameraDevice(OakCameraConfig config, OakCaptureFactory factory = makeDepthAiCaptureSource);
    ~OakCameraDevice();

    OakCameraDevice(const OakCameraDevice&) = delete;
    OakCameraDevice& operator=(const OakCameraDevice&) = delete;

    void start();
    void stop();

    OakStatus status() const;
    OakStatus savePhoto(std::optional<std::chrono::steady_clock::time_point> checkpointDeadline = {},
                        const std::function<bool()> &cancelled = [] { return false; });
    OakStatus startRecording();
    OakStatus stopRecording();
    Json::Value settings() const;
    Json::Value capabilities() const;
    // Persistence and concurrency checks complete before a pending result is returned.
    Json::Value updateSettings(const Json::Value& request);

    bool waitForNextJpeg(std::uint64_t afterFrameId, std::uint64_t& outFrameId, std::vector<std::uint8_t>& outJpeg, std::chrono::milliseconds timeout);
    std::optional<std::vector<std::uint8_t>> latestJpeg() const;
    Json::Value depthStatus() const;
    // Requests a short transport lease; encodes each format once per new frame.
    bool waitForDepthImage(bool png, std::uint64_t afterFrameId, OakDepthImage& result,
                           std::chrono::milliseconds timeout);

  private:
    void runCaptureLoop();
    static std::string makeTimestamp();
    std::vector<std::uint8_t> encodeJpeg(const cv::Mat& frame) const;
    OakStatus currentStatusLocked() const;
    bool hasFreshFrameLocked() const;
    bool hasFreshCaptureLocked() const;
    bool hasFreshNativeFrameLocked() const;
    void clearFramesLocked();
    bool hasFreshDepthLocked() const;
    Json::Value depthStatusLocked() const;

    OakCameraConfig config_;
    OakCaptureFactory factory_;
    std::mutex lifecycleMutex_;
    OakMediaSettings desiredSettings_, activeSettings_;
    std::uint64_t settingsRevision_ = 1, activeRevision_ = 0;
    std::uint64_t persistedRevision_ = 0;
    bool reconfigure_ = false, hasActiveSettings_ = false;
    std::optional<OakMediaSettings> rollbackSettings_;
    std::string applyState_ = "pending", settingsError_, persistenceError_;
    Json::Value settingsLocked() const;

    mutable std::mutex mutex_;
    OakCameraControlMutex controlMutex_;
    mutable std::condition_variable frameCv_;

    std::atomic<bool> running_{false};
    std::thread worker_;

    bool cameraConnected_ = false;
    bool recording_ = false;
    bool nativeDemand_ = false;
    bool checkpointFramePending_ = false;
    std::string lastMessage_ = "not started";
    std::string deviceId_;
    std::string lastPhotoPath_;
    std::string lastRecordingPath_;
    std::optional<OakRecordingEncoding> lastRecordingEncoding_;
    std::uint64_t frameId_ = 0;
    std::uint64_t reconnectCount_ = 0;
    std::string lastCaptureError_;
    std::chrono::steady_clock::time_point lastFrameTime_{};
    std::chrono::steady_clock::time_point lastCaptureFrameTime_{}, previewDemandUntil_{};
    std::uint64_t captureFrameId_ = 0;

    std::vector<std::uint8_t> latestJpeg_;
    std::shared_ptr<const std::vector<std::uint8_t>> latestNativeYuv_;
    std::chrono::steady_clock::time_point lastNativeFrameTime_{};
    std::chrono::steady_clock::time_point lastRecordingFrameTime_{};
    std::chrono::steady_clock::time_point recordingDemandStarted_{};
    std::uint64_t nativeFrameId_ = 0;
    OakCaptureInfo captureInfo_;
    cv::Mat latestDepth_;
    std::uint64_t depthFrameId_ = 0;
    std::chrono::steady_clock::time_point lastDepthFrameTime_{}, depthDemandUntil_{};
    std::mutex depthEncodingMutex_;
    OakDepthImage cachedDepthPng_, cachedDepthJpeg_;
    OakNativeRecorder writer_;
};

std::string oakStatusToJson(const OakStatus& status);
std::string oakEscapeJson(const std::string& text);
void validateOakCameraConfig(const OakCameraConfig& config);
