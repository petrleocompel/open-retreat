#pragma once

// The `.rxm` atlas of a Rachel's Retreat scene (port/GAP-M2.md section 7): texture pages and the image rectangles on them.

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace choco::games::rachel {

class Attrs;

// One page: `file` names the image without extension (a JPG and its .mask.png).
struct AtlasPage {
  std::string id, file;
  int w = 0, h = 0;
};

// One image: a rectangle of a page and its pivot (px, py: the image pixel that lands on the object's position).
struct AtlasImage {
  std::string id;
  int page = -1;  // index into pages(), -1 when the texture id is unknown
  int x = 0, y = 0, w = 0, h = 0, px = 0, py = 0;
};

class Atlas {
 public:
  // Reads `<resources><textures><texture/>..</textures><images><image/>..</images>`. A file that is not well-formed XML (two
  // shipped .rxm have a stray </empties>) is read by scanning for its texture and image tags instead. False only when
  // neither finds a <resources> element.
  bool parse(std::string_view text, std::string& error);
  // Adds another atlas's pages and images (a scene with several .rxm); a later image of the same id wins.
  void merge(const Atlas& other);
  const AtlasImage* image(std::string_view id) const;
  const std::vector<AtlasPage>& pages() const { return pages_; }
  std::size_t imageCount() const { return images_.size(); }
  // True when the last parse fell back to the tag scan.
  bool scanned() const { return scanned_; }

 private:
  void addTexture(const Attrs& a);
  void addImage(const Attrs& a);
  std::vector<AtlasPage> pages_;
  std::map<std::string, AtlasImage, std::less<>> images_;
  bool scanned_ = false;
};

}  // namespace choco::games::rachel
