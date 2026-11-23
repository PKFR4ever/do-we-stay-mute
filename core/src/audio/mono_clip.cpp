#include "dwsm/audio/mono_clip.hpp"

#include "dwsm/audio/wav_info.hpp"

#include <algorithm>
#include <array>

namespace dwsm::audio {

MonoReadResult read_mono_pcm16(std::istream& stream) {
    const auto inspected = inspect_wav(stream);
    if (!std::holds_alternative<WavInfo>(inspected)) return MonoReadError::invalid_wav;
    const auto info = std::get<WavInfo>(inspected);
    if (info.format_tag != 1 || info.bits_per_sample != 16 || info.channels != 1)
        return MonoReadError::requires_mono_pcm16;
    if (info.frames == 0) return MonoReadError::empty_audio;
    constexpr std::uint64_t max_frames = 12'000'000;
    if (info.frames > max_frames) return MonoReadError::too_long;
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(info.data_offset), std::ios::beg);
    if (!stream) return MonoReadError::unreadable_audio;

    MonoClip clip{info.sample_rate, {}};
    clip.samples.reserve(static_cast<std::size_t>(info.frames));
    std::array<unsigned char, 8192> bytes{};
    std::uint64_t remaining = info.frames;
    while (remaining > 0) {
        const auto frames = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, bytes.size() / 2));
        if (!stream.read(reinterpret_cast<char*>(bytes.data()),
                         static_cast<std::streamsize>(frames * 2)))
            return MonoReadError::unreadable_audio;
        for (std::size_t i = 0; i < frames; ++i) {
            const int unsigned_sample = static_cast<int>(bytes[i * 2]) |
                                        (static_cast<int>(bytes[i * 2 + 1]) << 8);
            const int sample = unsigned_sample < 32768 ? unsigned_sample : unsigned_sample - 65536;
            clip.samples.push_back(static_cast<float>(sample / 32768.0));
        }
        remaining -= frames;
    }
    return clip;
}

const char* describe(MonoReadError error) noexcept {
    switch (error) {
    case MonoReadError::invalid_wav: return "invalid or unsupported WAV container";
    case MonoReadError::requires_mono_pcm16: return "analysis requires mono PCM16 WAV";
    case MonoReadError::too_long: return "audio exceeds the 12-million-frame analysis limit";
    case MonoReadError::empty_audio: return "WAV contains no audio frames";
    case MonoReadError::unreadable_audio: return "WAV audio data could not be read";
    }
    return "unknown mono WAV error";
}

} // namespace dwsm::audio
