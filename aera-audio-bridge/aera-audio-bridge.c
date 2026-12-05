/*
 * Copyright (C) 2026 AERA Recovery Project contributors
 * SPDX-License-Identifier: Apache-2.0
 *
 * ALSA audio bridge for Xiaomi Redmi Note 12 Pro 5G (ruby / MT6877) in
 * recovery. Implements the AERA abstract-socket audio protocol using bionic's
 * <sound/asound.h> kernel UAPI ioctls without external tinyalsa dependencies.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include <sound/asound.h>

static const uid_t kBrowserUid = 99090;
static const uid_t kMediaUid = 99092;
static const uid_t kDoomUid = 99094;
static const uint32_t kMagic = 0x41525041U;
static const uint32_t kRate = 48000U;
static const uint32_t kChannels = 2U;
static const uint32_t kBits = 16U;
static const char kSocketName[] = "aera-browser-audio-v1";
static const char kVolumePath[] = "/tmp/aera-audio-volume";

static volatile sig_atomic_t g_stop = 0;

static void HandleStop(int sig) {
  (void)sig;
  g_stop = 1;
}

static void MaskSetBit(struct snd_mask* mask, unsigned int bit) {
  if (bit < SNDRV_MASK_MAX) {
    mask->bits[bit / 32U] |= (1U << (bit % 32U));
  }
}

static void HwParamInit(struct snd_pcm_hw_params* p) {
  memset(p, 0, sizeof(*p));
  p->rmask = ~0U;
  for (size_t i = 0; i < sizeof(p->masks) / sizeof(p->masks[0]); ++i) {
    memset(p->masks[i].bits, 0xff, sizeof(p->masks[i].bits));
  }
  for (size_t i = 0; i < sizeof(p->intervals) / sizeof(p->intervals[0]); ++i) {
    p->intervals[i].min = 0U;
    p->intervals[i].max = ~0U;
    p->intervals[i].openmin = 0;
    p->intervals[i].openmax = 0;
    p->intervals[i].integer = 0;
    p->intervals[i].empty = 0;
  }
}

static void HwParamSetMask(struct snd_pcm_hw_params* p, int param, unsigned int val) {
  struct snd_mask* m = &p->masks[param - SNDRV_PCM_HW_PARAM_FIRST_MASK];
  memset(m->bits, 0, sizeof(m->bits));
  MaskSetBit(m, val);
}

static void HwParamSetVal(struct snd_pcm_hw_params* p, int param, unsigned int val) {
  struct snd_interval* iv = &p->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
  iv->min = val;
  iv->max = val;
  iv->openmin = 0;
  iv->openmax = 0;
  iv->integer = 1;
  iv->empty = 0;
}

static void HwParamSetMin(struct snd_pcm_hw_params* p, int param, unsigned int min_val) {
  struct snd_interval* iv = &p->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
  if (iv->min < min_val) iv->min = min_val;
}

static unsigned int HwParamGetVal(const struct snd_pcm_hw_params* p, int param) {
  const struct snd_interval* iv = &p->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
  return iv->min;
}

static bool IsTargetMixerControl(const char* name, long* desired_val) {
  static const char* const kEnableSwitches[] = {
      "Audio_DL1_Speaker_Enable",
      "Audio_Speaker_Enable",
      "Ext_Speaker_Amp Switch",
      "Speaker Switch",
      "I2S3_CH1 DL1_CH1",
      "I2S3_CH2 DL1_CH2",
      "I2S1_CH1 DL1_CH1",
      "I2S1_CH2 DL1_CH2",
      "I2S5_CH1 DL1_CH1",
      "I2S5_CH2 DL1_CH2",
      "ADDA_DL_CH1 DL1_CH1",
      "ADDA_DL_CH2 DL1_CH2",
      "aw_dev_0_switch",
      "aw882xx_smartpa_switch",
  };
  for (size_t i = 0; i < sizeof(kEnableSwitches) / sizeof(kEnableSwitches[0]); ++i) {
    if (strcmp(name, kEnableSwitches[i]) == 0) {
      *desired_val = 1;
      return true;
    }
  }
  if (strcmp(name, "Speaker_Volume") == 0 ||
      strcmp(name, "Speaker Volume") == 0 ||
      strcmp(name, "Master Playback Volume") == 0) {
    *desired_val = 15;
    return true;
  }
  return false;
}

static void EnableSpeakerMixer(void) {
  int ctl = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
  if (ctl < 0) return;

  struct snd_ctl_elem_list list;
  memset(&list, 0, sizeof(list));
  if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0 || list.count == 0 ||
      list.count > 4096) {
    close(ctl);
    return;
  }

  struct snd_ctl_elem_id* ids = calloc(list.count, sizeof(*ids));
  if (!ids) {
    close(ctl);
    return;
  }

  list.offset = 0;
  list.space = list.count;
  list.pids = ids;
  if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0) {
    free(ids);
    close(ctl);
    return;
  }

  for (unsigned int i = 0; i < list.used; ++i) {
    const char* name = (const char*)ids[i].name;
    long target = 0;
    if (!IsTargetMixerControl(name, &target)) continue;

    struct snd_ctl_elem_info info;
    memset(&info, 0, sizeof(info));
    info.id = ids[i];
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) continue;
    if (!(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE)) continue;

    struct snd_ctl_elem_value val;
    memset(&val, 0, sizeof(val));
    val.id = ids[i];
    if (ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_READ, &val) < 0) continue;

    unsigned int count = info.count > 0 ? info.count : 1;
    if (count > 128) count = 128;

    if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN) {
      for (unsigned int c = 0; c < count; ++c) {
        val.value.integer.value[c] = target ? 1L : 0L;
      }
      ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &val);
    } else if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER) {
      long clamped = target;
      if (clamped < info.value.integer.min) clamped = info.value.integer.min;
      if (clamped > info.value.integer.max) clamped = info.value.integer.max;
      for (unsigned int c = 0; c < count; ++c) {
        val.value.integer.value[c] = clamped;
      }
      ioctl(ctl, SNDRV_CTL_IOCTL_ELEM_WRITE, &val);
    }
  }

  free(ids);
  close(ctl);
}

static int OpenAlsaPlayback(unsigned int* out_period_frames) {
  for (int dev = 0; dev < 16; ++dev) {
    char path[32];
    snprintf(path, sizeof(path), "/dev/snd/pcmC0D%dp", dev);
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) continue;

    struct snd_pcm_hw_params hw;
    HwParamInit(&hw);
    HwParamSetMask(&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    HwParamSetMask(&hw, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
    HwParamSetMask(&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, 0);
    HwParamSetVal(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, kChannels);
    HwParamSetVal(&hw, SNDRV_PCM_HW_PARAM_RATE, kRate);
    HwParamSetMin(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, 480);
    HwParamSetMin(&hw, SNDRV_PCM_HW_PARAM_PERIODS, 2);

    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) < 0) {
      close(fd);
      continue;
    }

    unsigned int period_size = HwParamGetVal(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE);
    unsigned int buffer_size = HwParamGetVal(&hw, SNDRV_PCM_HW_PARAM_BUFFER_SIZE);
    if (period_size == 0) period_size = 960;
    if (buffer_size < period_size * 2U) buffer_size = period_size * 2U;

    struct snd_pcm_sw_params sw;
    memset(&sw, 0, sizeof(sw));
    sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
    sw.period_step = 1;
    sw.avail_min = period_size;
    sw.xfer_align = 1;
    sw.start_threshold = period_size;
    sw.stop_threshold = buffer_size;
    sw.silence_threshold = 0;
    sw.silence_size = 0;
    sw.boundary = buffer_size;

    if (ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0 ||
        ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
      close(fd);
      continue;
    }

    *out_period_frames = period_size;
    return fd;
  }
  return -1;
}

static int ReadAll(int fd, void* output, size_t size) {
  uint8_t* cursor = (uint8_t*)output;
  while (size && !g_stop) {
    const ssize_t count = read(fd, cursor, size);
    if (count > 0) {
      cursor += count;
      size -= (size_t)count;
      continue;
    }
    if (count < 0 && errno == EINTR) continue;
    return 0;
  }
  return size == 0;
}

static int ReadVolumePercent(void) {
  int fd = open(kVolumePath, O_RDONLY | O_CLOEXEC);
  if (fd < 0) return 30;
  char buf[16];
  ssize_t n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (n <= 0) return 30;
  buf[n] = '\0';
  long v = strtol(buf, NULL, 10);
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  return (int)v;
}

static void ScaleS16Le(int16_t* samples, size_t count, int volume_pct) {
  if (volume_pct >= 100) return;
  if (volume_pct <= 0) {
    memset(samples, 0, count * sizeof(int16_t));
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    int32_t s = (int32_t)samples[i] * volume_pct / 100;
    samples[i] = (int16_t)s;
  }
}

static bool WritePcmFrames(int pcm_fd, const uint8_t* bytes, size_t frame_count) {
  const size_t frame_bytes = kChannels * (kBits / 8U);
  size_t remaining = frame_count;
  const uint8_t* cursor = bytes;

  while (remaining > 0 && !g_stop) {
    struct snd_xferi xfer;
    memset(&xfer, 0, sizeof(xfer));
    xfer.buf = (void*)cursor;
    xfer.frames = (snd_pcm_uframes_t)remaining;
    if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer) < 0) {
      if (errno == EINTR) continue;
      if (errno == EPIPE || errno == ESTRPIPE) {
        if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_PREPARE) == 0) continue;
      }
      return false;
    }
    if (xfer.result <= 0) return false;
    cursor += (size_t)xfer.result * frame_bytes;
    remaining -= (size_t)xfer.result;
  }
  return true;
}

static void HandleClient(int client) {
  struct ucred credentials;
  memset(&credentials, 0, sizeof(credentials));
  socklen_t credentials_size = sizeof(credentials);
  if (getsockopt(client, SOL_SOCKET, SO_PEERCRED, &credentials,
                 &credentials_size) != 0 ||
      credentials_size != sizeof(credentials) ||
      (credentials.uid != kBrowserUid && credentials.uid != kMediaUid &&
       credentials.uid != kDoomUid && credentials.uid != 0)) {
    return;
  }

  uint32_t hello[4] = {0};
  if (!ReadAll(client, hello, sizeof(hello)) || hello[0] != kMagic ||
      hello[1] != kRate || hello[2] != kChannels || hello[3] != kBits) {
    return;
  }

  EnableSpeakerMixer();
  unsigned int period_frames = 960;
  int pcm_fd = OpenAlsaPlayback(&period_frames);

  uint8_t buffer[8192];
  const size_t frame_bytes = kChannels * (kBits / 8U);
  size_t carry = 0;
  unsigned int tick = 0;
  int volume = ReadVolumePercent();

  while (!g_stop) {
    const ssize_t count = read(client, buffer + carry, sizeof(buffer) - carry);
    if (count < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (count == 0) break;

    size_t total = carry + (size_t)count;
    size_t frames = total / frame_bytes;
    size_t consumed = frames * frame_bytes;
    carry = total - consumed;

    if (pcm_fd >= 0 && frames > 0) {
      if ((tick++ & 7U) == 0) {
        volume = ReadVolumePercent();
      }
      ScaleS16Le((int16_t*)buffer, frames * kChannels, volume);
      if (!WritePcmFrames(pcm_fd, buffer, frames)) {
        close(pcm_fd);
        pcm_fd = -1;
      }
    }

    if (carry > 0 && consumed > 0) {
      memmove(buffer, buffer + consumed, carry);
    }
  }

  if (pcm_fd >= 0) {
    ioctl(pcm_fd, SNDRV_PCM_IOCTL_DRAIN);
    close(pcm_fd);
  }
}

int main(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "--bootstrap") == 0) {
    EnableSpeakerMixer();
    return 0;
  }

  if (argc != 2 || strcmp(argv[1], "--browser-audio") != 0 || getuid() != 0) {
    fprintf(stderr,
            "Usage (root recovery only): aera-audio-bridge --browser-audio|--bootstrap\n");
    return 64;
  }

  signal(SIGPIPE, SIG_IGN);
  signal(SIGTERM, HandleStop);
  signal(SIGINT, HandleStop);
  prctl(PR_SET_PDEATHSIG, SIGTERM, 0, 0, 0);

  EnableSpeakerMixer();

  const int server = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (server < 0) return 70;

  struct sockaddr_un address;
  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  memcpy(address.sun_path + 1, kSocketName, sizeof(kSocketName) - 1);
  const socklen_t address_size = (socklen_t)(
      offsetof(struct sockaddr_un, sun_path) + 1 + sizeof(kSocketName) - 1);

  if (bind(server, (const struct sockaddr*)&address, address_size) != 0 ||
      listen(server, 4) != 0) {
    close(server);
    return 70;
  }

  while (!g_stop) {
    const int client = accept4(server, NULL, NULL, SOCK_CLOEXEC);
    if (client < 0) {
      if (errno == EINTR) continue;
      break;
    }
    HandleClient(client);
    close(client);
  }

  close(server);
  return 0;
}
