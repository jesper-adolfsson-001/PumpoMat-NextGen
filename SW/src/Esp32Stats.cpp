#include "Stats.h"
#include "Esp32Hal.h"
#include <esp_littlefs.h>
#include <esp_partition.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
#ifdef PM_STATS_FLASH_CHECK
constexpr const char* filename="/stats/bench3-week-%u.bin";
constexpr const char* previous="/stats/bench-week-%u.bin";
constexpr const char* temp="/stats/bench-week.tmp";
#else
constexpr const char* filename="/stats/pm3-week-%u.bin";
constexpr const char* previous="/stats/pm2-week-%u.bin";
constexpr const char* temp="/stats/pm2-week.tmp";
#endif
// The PumpoMat table keeps the LittleFS partition label "spiffs". Never
// reformat an existing filesystem (including an old SPIFFS volume) on error.
bool erased(const esp_partition_t* partition) {
  uint8_t bytes[256];
  if (!partition || partition->encrypted || partition->size%sizeof(bytes)) return false;
  for (size_t pos=0;pos<partition->size;pos+=sizeof(bytes)) {
    if (esp_partition_read(partition,pos,bytes,sizeof(bytes))!=ESP_OK) return false;
    for (auto value:bytes) if (value!=0xff) return false;
  }
  return true;
}

class FlashStats final : public pumpomat::StatsStorage {
  bool mounted=false, blank=false;
  bool mount(bool writing) {
    if (mounted) return true;
    esp_vfs_littlefs_conf_t config{};
    config.base_path="/stats";
    config.partition_label="spiffs";
    if (!blank) {
      if (esp_vfs_littlefs_register(&config)==ESP_OK) return mounted=true;
      blank=erased(esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                    ESP_PARTITION_SUBTYPE_DATA_SPIFFS,config.partition_label));
    }
    if (!blank || !writing) return false;
    blank=false;
    if (esp_littlefs_format(config.partition_label)!=ESP_OK) return false;
    mounted=esp_vfs_littlefs_register(&config)==ESP_OK;
    return mounted;
  }

 public:
  bool mountForWeb(bool installing) { return mount(installing); }

  bool clearHistory() override {
    if (!mount(false)) return blank;
    char path[32];
    for (unsigned slot=0;slot<slotCount+previousSlots;++slot) {
      snprintf(path,sizeof(path),slot<slotCount ? filename : previous,slot<slotCount ? slot : slot-slotCount);
      if (unlink(path)!=0 && errno!=ENOENT) return false;
    }
    return unlink(temp)==0 || errno==ENOENT;
  }

  bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size) override {
    return readSlot(filename,slot,bytes,size);
  }

  bool readPrevious(unsigned slot,uint8_t* bytes,unsigned& size) override {
    return readSlot(previous,slot,bytes,size);
  }

  bool readSlot(const char* pattern,unsigned slot,uint8_t* bytes,unsigned& size) {
    size=0;
    if (!mount(false)) return blank;
    char path[32];
    snprintf(path,sizeof(path),pattern,slot);
    const int fd=open(path,O_RDONLY);
    if (fd<0) return errno==ENOENT;
    const auto length=lseek(fd,0,SEEK_END);
    const bool ok=length>0 && length<=maxBytes && lseek(fd,0,SEEK_SET)==0 &&
                  read(fd,bytes,length)==length;
    if (close(fd)!=0 || !ok) return false;
    size=unsigned(length);
    return true;
  }

  bool replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size) override {
    if (!mount(true)) return false;
    char path[32];
    snprintf(path,sizeof(path),filename,slot);
    const int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC,0666);
    if (fd<0) return false;
    const bool ok=write(fd,bytes,size)==int(size) && fsync(fd)==0;
    if (close(fd)!=0 || !ok) return false;
    return rename(temp,path)==0;
  }
};

FlashStats& flashStats() {
  static FlashStats stats;
  return stats;
}
}  // namespace

#ifdef PM_STATS_FLASH_CHECK
pumpomat::StatsStorage* benchStorage() { return &flashStats(); }
#else
pumpomat::StatsStorage* Esp32Hal::statsStorage() { return &flashStats(); }
bool mountWebVolume(bool installing) { return flashStats().mountForWeb(installing); }
#endif
