#include "games/rachel/AudioEvents.h"

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "assets/Xml.h"

namespace choco::games::rachel {
namespace {

using audio::EventDef;
using audio::Group;
using audio::Kind;
using audio::StopGroup;

struct Node {
  std::string name, type, parent, resource, url, child;
  std::vector<std::string> sounds;
  bool loop = false;
  // Arrangement timeline, in samples. -1 when the node does not state one.
  int64_t start = -1, end = -1;
  int fadeIn = -1, fadeOut = -1;  // MasterModeFadeTime / SourceModeFadeTime, ms
};

std::string trim(std::string s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  std::size_t i = 0;
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  return s.substr(i);
}

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string field(const pugi::xml_node& set, const char* name) {
  const pugi::xml_node n = set.child(name);
  return n ? trim(n.child_value()) : std::string();
}

int64_t numberField(const pugi::xml_node& set, const char* name) {
  const std::string v = field(set, name);
  if (v.empty()) return -1;
  char* end = nullptr;
  const long long n = std::strtoll(v.c_str(), &end, 10);
  if (end == v.c_str()) return -1;
  return static_cast<int64_t>(n);
}

std::vector<std::string> stringList(const pugi::xml_node& set, const char* name) {
  std::vector<std::string> out;
  const pugi::xml_node list = set.child(name).child("StringList");
  for (pugi::xml_node s = list.child("String"); s; s = s.next_sibling("String")) {
    std::string v = trim(s.child_value());
    if (!v.empty()) out.push_back(std::move(v));
  }
  return out;
}

// Basename of a sample path, or empty when `text` is an object name rather than a file.
std::string sampleFile(const std::string& text) {
  if (text.empty()) return {};
  const std::string slashed = [&] {
    std::string s = text;
    for (char& c : s)
      if (c == '\\') c = '/';
    return s;
  }();
  const std::size_t slash = slashed.find_last_of('/');
  const std::string base = slashed.substr(slash == std::string::npos ? 0 : slash + 1);
  const std::size_t dot = base.find_last_of('.');
  if (dot == std::string::npos || dot == 0) return {};
  const std::string ext = lower(base.substr(dot));
  if (ext != ".ogg" && ext != ".wav") return {};
  return base.substr(0, dot) + ".ogg";
}

struct Sample {
  std::string file;  // basename, ".ogg"
  bool loop = false;
  int64_t start = -1, end = -1;  // the loop box's place on the arrangement timeline
};

// Depth-first, SoundList order. A cue that is not a mode window plays the first sample.
// A `*_mode_N` clip keeps every sample whose loop box overlaps that clip's window.
std::vector<Sample> walk(const std::unordered_map<std::string, std::vector<Node>>& by, const std::string& name,
                         std::vector<std::string>& stack) {
  if (name.empty()) return {};
  for (const std::string& s : stack)
    if (s == name) return {};
  stack.push_back(name);
  std::vector<Sample> found;
  auto add = [&](Sample s) {
    for (const Sample& have : found)
      if (have.file == s.file) return;
    found.push_back(std::move(s));
  };
  const auto it = by.find(name);
  if (it != by.end()) {
    for (const Node& n : it->second) {
      if (const std::string file = sampleFile(n.resource); !file.empty()) add({file, n.loop, n.start, n.end});
      else if (const std::string url = sampleFile(n.url); !url.empty()) add({url, n.loop, n.start, n.end});
      else if (!n.resource.empty())
        for (Sample& s : walk(by, n.resource, stack)) add(std::move(s));
      if (!n.child.empty())
        for (Sample& s : walk(by, n.child, stack)) add(std::move(s));
      for (const std::string& sound : n.sounds)
        for (Sample& s : walk(by, sound, stack)) add(std::move(s));
    }
  }
  stack.pop_back();
  return found;
}

// One mode cue: the stems that sit in its window, mixed together from sample 0 and looped.
EventDef modeEvent(const std::string& name, const std::vector<Sample>& stems, int fadeIn, int fadeOut) {
  EventDef d;
  d.name = name;
  d.kind = Kind::Music;
  d.group = Group::Music;
  d.loop = true;
  d.fadeMs = fadeIn;
  d.srcFadeMs = fadeOut;
  d.music.present = true;
  d.music.status = "inferred";
  d.music.loop = true;
  for (const Sample& s : stems) {
    d.files.push_back(s.file);
    d.fileRes.push_back({"cadi/audio/" + s.file, {}});
    d.music.layers.push_back(s.file);
  }
  return d;
}

EventDef playEvent(const std::string& name, Kind kind, Group group, const Sample& sample) {
  EventDef d;
  d.name = name;
  d.kind = kind;
  d.group = group;
  d.files = {sample.file};
  d.fileRes = {{"cadi/audio/" + sample.file, {}}};
  d.loop = sample.loop || kind == Kind::MusicFile || kind == Kind::Loop;
  return d;
}

EventDef stopGroup(const std::string& name, StopGroup group) {
  EventDef d;
  d.name = name;
  d.kind = Kind::Stop;
  d.stopGroup = group;
  return d;
}

EventDef stopOne(const std::string& name, int target) {
  EventDef d;
  d.name = name;
  d.kind = Kind::Stop;
  d.stopTarget = target;
  return d;
}

EventDef volumeEvent(const std::string& name) {
  EventDef d;
  d.name = name;
  d.kind = Kind::Volume;
  return d;
}

bool taken(const std::vector<EventDef>& events, const std::string& name) {
  for (const EventDef& e : events)
    if (e.name == name) return true;
  return false;
}

}  // namespace

std::unique_ptr<const audio::EventTable> cadiAudioEvents(const assets::AssetFS& fs) {
  const std::optional<std::string> xml = fs.readText("cadi/project.xml");
  if (!xml) return nullptr;
  assets::Xml doc;
  if (!doc.parse(*xml) || std::strcmp(doc.root().name(), "Project") != 0) return nullptr;

  std::unordered_map<std::string, std::vector<Node>> by;
  std::vector<Node> order;
  for (pugi::xml_node set = doc.root().child("PropertySet"); set; set = set.next_sibling("PropertySet")) {
    Node n;
    n.name = field(set, "Name");
    if (n.name.empty()) continue;
    n.type = field(set, "PlayerType");
    n.parent = field(set, "Parent");
    n.resource = field(set, "ResourceName");
    n.url = field(set, "Url");
    n.child = field(set, "ChildName");
    n.sounds = stringList(set, "SoundList");
    n.loop = lower(field(set, "ResourceLoopEnabled")) == "true" || lower(field(set, "TimeLineLoopEnabled")) == "true";
    n.start = numberField(set, "TimeLineStartPosition");
    n.end = numberField(set, "TimeLineEndPosition");
    const int64_t fadeIn = numberField(set, "MasterModeFadeTime");
    const int64_t fadeOut = numberField(set, "SourceModeFadeTime");
    n.fadeIn = fadeIn < 0 ? -1 : static_cast<int>(fadeIn);
    n.fadeOut = fadeOut < 0 ? -1 : static_cast<int>(fadeOut);
    by[n.name].push_back(n);
    order.push_back(std::move(n));
  }

  auto exists = [&](const std::string& file) { return fs.exists("cadi/audio/" + file); };
  std::vector<std::string> stack;
  std::vector<EventDef> events;

  auto addPlay = [&](const std::string& name, Kind kind, Group group, const std::vector<Sample>& samples) {
    if (name.empty() || taken(events, name) || samples.empty() || !exists(samples[0].file)) return;
    Sample first = samples[0];
    first.loop = first.loop || kind == Kind::MusicFile || kind == Kind::Loop;
    events.push_back(playEvent(name, kind, group, first));
  };

  for (const Node& n : order) {
    if (n.type == "MixerChannel" && n.parent == "New Mixer 2") {
      const std::vector<Sample> samples = walk(by, n.name, stack);
      const std::string lowName = lower(n.name);
      const bool loop = lowName.size() >= 5 && lowName.compare(lowName.size() - 5, 5, "_loop") == 0;
      bool sampleLoops = loop;
      for (const Sample& s : samples)
        if (s.loop) sampleLoops = true;
      addPlay(n.name, sampleLoops ? Kind::Loop : Kind::Oneshot, Group::Sfx, samples);
    } else if (n.type == "MixerChannel" && n.parent == "New Mixer 3") {
      addPlay(n.name, Kind::MusicFile, Group::Music, walk(by, n.name, stack));
    } else if (n.type == "ArrangementClip") {
      const std::vector<Sample> samples = walk(by, n.name, stack);
      // A mode clip is a window on a shared arrangement. The stem that overlaps the window is the one
      // that mode plays; a window that covers two stems layers both. menu_music has no `_mode_` name and
      // stays the first sample, which is what M6 listens for.
      const bool mode = n.name.find("_mode_") != std::string::npos && n.start >= 0 && n.end > n.start;
      if (mode) {
        std::vector<Sample> stems;
        for (const Sample& s : samples) {
          if (s.start < 0 || s.end <= s.start) continue;
          if (s.start < n.end && n.start < s.end && exists(s.file)) stems.push_back(s);
        }
        if (!taken(events, n.name) && !stems.empty())
          events.push_back(modeEvent(n.name, stems, n.fadeIn, n.fadeOut));
      } else {
        addPlay(n.name, Kind::MusicFile, Group::Music, samples);
      }
    } else if (n.type == "Arrangement" && n.parent == "Events") {
      if (n.name == "Music Volume" || n.name == "Sfx Volume" || n.name == "Environments Volume") {
        if (!taken(events, n.name)) events.push_back(volumeEvent(n.name));
      }
    }
  }

  // The EXE posts the singular (`bamboo_environment`); the project names the mixer `bamboo_environments`.
  const std::size_t plays = events.size();
  for (std::size_t i = 0; i < plays; ++i) {
    const std::string& name = events[i].name;
    if (name.size() < 2 || name.back() != 's') continue;
    const std::string singular = name.substr(0, name.size() - 1);
    if (!taken(events, singular)) {
      EventDef alias = events[i];
      alias.name = singular;
      events.push_back(std::move(alias));
    }
  }

  if (!taken(events, "stop_music")) events.push_back(stopGroup("stop_music", StopGroup::Music));
  if (!taken(events, "stop_environments")) events.push_back(stopGroup("stop_environments", StopGroup::Environments));
  if (!taken(events, "stop_waves")) events.push_back(stopGroup("stop_waves", StopGroup::Environments));
  if (!taken(events, "stop_sfx")) events.push_back(stopGroup("stop_sfx", StopGroup::Sfx));

  const std::size_t beforeStops = events.size();
  for (std::size_t i = 0; i < beforeStops; ++i) {
    if (events[i].kind != Kind::Loop && events[i].kind != Kind::Oneshot && events[i].kind != Kind::MusicFile) continue;
    const std::string stopName = "stop_" + events[i].name;
    if (taken(events, stopName)) continue;
    events.push_back(stopOne(stopName, static_cast<int>(i)));
  }

  if (events.empty()) return nullptr;
  return std::make_unique<const audio::EventTable>(std::move(events));
}

}  // namespace choco::games::rachel
