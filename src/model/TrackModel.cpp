#include "TrackModel.h"

namespace angeldaw {

std::string trackTypeToString(TrackType t) {
    switch (t) {
        case TrackType::Audio:  return "Audio";
        case TrackType::Midi:   return "Midi";
        case TrackType::Group:  return "Group";
        case TrackType::Return: return "Return";
        case TrackType::Master: return "Master";
    }
    return "Audio";
}

TrackType stringToTrackType(const std::string& s) {
    if (s == "Audio")  return TrackType::Audio;
    if (s == "Midi")   return TrackType::Midi;
    if (s == "Group")  return TrackType::Group;
    if (s == "Return") return TrackType::Return;
    if (s == "Master") return TrackType::Master;
    return TrackType::Audio;
}

} // namespace angeldaw
