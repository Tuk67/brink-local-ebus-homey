#pragma once

#if defined(EBUS_INTERNAL)
#include <Ebus.h>
#include <cJSON.h>

#include <map>
#include <queue>
#include <string>
#include <vector>

#include "Command.hpp"

// Active commands are sent on the eBUS at scheduled intervals, and the received
// data is saved. Passive received messages are compared against defined
// commands, and if they match, the received data is also saved. Furthermore, it
// is possible to send individual commands to the eBUS. The results are returned
// along with the command as raw data. Defined messages (filter function) can be
// forwarded. Scanning of eBUS devices is also available.

class Schedule {
 public:
  Schedule() = default;

  void start(ebus::Bus* bus, ebus::Request* request, ebus::Handler* handler);
  void stop();

  void setSendInquiryOfExistence(const bool enable);
  void setFirstCommandAfterStart(const uint8_t delay);

  void handleScanFull();
  void handleScan();
  void handleScanAddresses(const std::vector<std::string>& addresses);
  void handleScanVendor();

  void handleSend(const std::vector<uint8_t>& command);
  void handleSend(const std::vector<std::string>& commands);

  void handleWrite(const std::vector<uint8_t>& command);

  bool handleAllowedRead(const std::string& key);
  const std::string getAllowedReadResultJson() const;
  bool handleAllowedWrite(const std::string& key, const int32_t rawValue);
  const std::string getAllowedWriteResultJson() const;
  const std::string getBrinkSemanticCommandJson() const;
  const std::string getBrinkStatusJson() const;

  void toggleForward(bool enable);
  void handleForwardFilter(const std::vector<std::string>& filters);

  void setPublishCounter(bool enable);
  bool getPublishCounter() const;
  void resetCounter();
  void publishCounter();
  const std::string getCounterJson();

  void setPublishTiming(bool enable);
  bool getPublishTiming() const;
  void resetTiming();
  void publishTiming();
  const std::string getTimingJson();

 private:
  ebus::Bus* ebusBus = nullptr;
  ebus::Request* ebusRequest = nullptr;
  ebus::Handler* ebusHandler = nullptr;

  volatile bool stopRunner = false;

  bool sendInquiryOfExistence = false;

  uint32_t firstCommandAfterStart = 10 * 1000;  // 10 seconds after start

  enum class Mode { schedule, internal, scan, fullscan, send, read, write };
  Mode mode = Mode::schedule;

  struct QueuedCommand {
    Mode mode;
    uint8_t priority;  // higher = higher priority
    std::vector<uint8_t> command;
    Command* scheduleCommand = nullptr;

    QueuedCommand(Mode m, uint8_t p, std::vector<uint8_t> cmd,
                  Command* scheduleCmd)
        : mode(m), priority(p), command(cmd), scheduleCommand(scheduleCmd) {}
  };

  struct CommandComparator {
    bool operator()(const QueuedCommand& lhs, const QueuedCommand& rhs) const {
      return lhs.priority < rhs.priority;
    }
  };

  std::priority_queue<QueuedCommand, std::vector<QueuedCommand>,
                      CommandComparator>
      commandQueue;

  struct ActiveCommand {
    QueuedCommand queuedCommand;
    uint8_t busAttempts;   // number of bus attempts
    uint8_t sendAttempts;  // number of send attempts
    uint32_t setTime;      // time when the command was set
    ActiveCommand(const QueuedCommand& qc, uint8_t busAtt, uint8_t sendAtt,
                  uint32_t st)
        : queuedCommand(qc),
          busAttempts(busAtt),
          sendAttempts(sendAtt),
          setTime(st) {}
  };

  ActiveCommand* activeCommand = nullptr;
  uint32_t activeCommandTimeout = 1 * 1000;  // 1 second after schedule

  uint32_t distanceScans = 10 * 1000;  // 10 seconds after start
  uint32_t lastScan = 0;               // in milliseconds

  uint32_t distanceFullScans = 500;  // 500 milliseconds between 2 scans
  uint32_t lastFullScan = 0;         // in milliseconds

  uint32_t busRequestFailed = 0;
  uint32_t sendingFailed = 0;

  std::string allowedReadKey;
  std::string allowedReadState = "idle";
  std::vector<uint8_t> allowedReadMaster;
  std::vector<uint8_t> allowedReadSlave;

  std::string allowedWriteKey;
  int32_t allowedWriteRawValue = 0;
  std::string allowedWriteState = "idle";
  std::vector<uint8_t> allowedWriteMaster;
  std::vector<uint8_t> allowedWriteSlave;

  struct CachedBrinkValue {
    bool valid = false;
    int32_t raw = 0;
    uint32_t updated = 0;
    bool hasRange = false;
    int32_t minimum = 0;
    int32_t maximum = 0;
    int32_t step = 0;
    int32_t defaultValue = 0;
  };

  CachedBrinkValue fanModeCache;
  CachedBrinkValue bypassStatusCache;
  CachedBrinkValue outsideTemperatureCache;
  std::map<std::string, CachedBrinkValue> selectedBrinkCache;
  uint8_t automaticReadIndex = 0;
  uint8_t slowAutomaticReadIndex = 0;
  uint32_t lastAutomaticRead = 0;
  uint32_t lastSlowAutomaticRead = 0;
  std::string priorityReadKey;
  uint32_t priorityReadDue = 0;
#if defined(BRINK_SEMANTIC_API)
  uint8_t bypassRefreshReadsRemaining = 0;
  uint32_t bypassRefreshDue = 0;
  uint8_t inletRefreshReadsRemaining = 0;
  uint32_t inletRefreshDue = 0;
#endif
#if defined(BRINK_SEMANTIC_API)
  uint32_t automaticReadInterval = 10 * 1000;
#else
  uint32_t automaticReadInterval = 15 * 1000;
#endif
  uint32_t slowAutomaticReadInterval = 60 * 1000;

  bool forward = false;
  std::vector<std::vector<uint8_t>> forwardfilters;

  bool counterEnabled = false;
  bool timingEnabled = false;

  enum class CallbackType { won, lost, telegram, error };

  struct CallbackEvent {
    CallbackType type;
    Mode mode;
    struct {
      ebus::MessageType messageType;
      ebus::TelegramType telegramType;
      std::vector<uint8_t> master;
      std::vector<uint8_t> slave;
      std::string message;
    } data;
  };

  ebus::Queue<CallbackEvent*> eventQueue{8};

  TaskHandle_t scheduleTaskHandle;

  static void taskFunc(void* arg);

  void handleEventQueue();

  void handleCommandQueue();

  void enqueueCommand(const QueuedCommand& cmd);

  bool queueAllowedRead(const std::string& key);

  void enqueueAutomaticRead(const uint32_t currentMillis);

  void updateBrinkCache(const std::vector<uint8_t>& master,
                        const std::vector<uint8_t>& slave);

  void enqueueScheduleCommand();

  void enqueueStartupScanCommands();

  void enqueueFullScanCommand();

  static void reactiveMasterSlaveCallback(const std::vector<uint8_t>& master,
                                          std::vector<uint8_t>* const slave);

  void processActive(const Mode& mode, const std::vector<uint8_t>& master,
                     const std::vector<uint8_t>& slave);

  void processPassive(const std::vector<uint8_t>& master,
                      const std::vector<uint8_t>& slave);
};

extern Schedule schedule;
#endif
