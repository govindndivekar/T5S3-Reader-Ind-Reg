#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "lib/DriveFolder/DriveFolder.h"

namespace {
int failures = 0;

void check(const bool ok, const char* what) {
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what);
  }
}

using Files = std::vector<std::pair<std::string, std::string>>;

Files parse(const std::string& html, const size_t chunk) {
  Files files;
  DriveFolder::ListingParser parser(
      [&files](const std::string& id, const std::string& name) { files.emplace_back(id, name); });
  for (size_t i = 0; i < html.size(); i += chunk) {
    parser.feed(html.data() + i, std::min(chunk, html.size() - i));
  }
  return files;
}

const std::string ID_A = "108RHF3bQb6dgOByv_KMGzHuktJOwU_jL";
const std::string ID_B = "1Sul7bhaimPjncS2GE73nVloSPQbtyzu-";
const std::string ID_C = "1aMZqPaU03E7XOQNXtjSCdguRHBaIQ82m";

void testFolderId() {
  using DriveFolder::extractFolderId;
  check(extractFolderId("https://drive.google.com/drive/folders/" + ID_C + "?usp=sharing") == ID_C, "share link");
  check(extractFolderId("  https://drive.google.com/drive/u/0/folders/" + ID_C + "\n") == ID_C, "link with account");
  check(extractFolderId("https://drive.google.com/open?id=" + ID_C) == ID_C, "open link");
  check(extractFolderId(ID_C) == ID_C, "bare id");
  check(extractFolderId("").empty(), "empty");
  check(extractFolderId("https://drive.google.com/drive/my-drive").empty(), "My Drive has no id");
  check(extractFolderId("https://drive.google.com/file/d/" + ID_A + "/view").empty(), "file link is not a folder");
  check(extractFolderId("https://drive.google.com/drive/folders/short").empty(), "id too short");
}

void testListing() {
  const std::string html =
      "<!DOCTYPE html><html><head><title>Books</title><style>a > b { }</style>"
      "<script>var s = '<a href=\"https://drive.google.com/file/d/" + ID_C + "/view\">no.epub</a>';</script></head>"
      "<body><div class=\"flip-entries\">"
      "<div class=\"flip-entry\" id=\"entry-" + ID_A + "\"><a href=\"https://drive.google.com/file/d/" + ID_A +
      "/view?usp=drive_web\" title=\"a > b\" target=\"_blank\"><div><img src=\"x.png\" alt=\"\"/></div>"
      "<div class=\"flip-entry-title\">Tom &amp; Huck&#39;s  &quot;Trip&quot;.epub</div></a>"
      "<div class=\"flip-entry-last-modified\"><div>Dec 28</div></div></div>\n"
      "<A HREF='https://drive.google.com/file/d/" + ID_B + "/view'>\n \xE0\xB2\x95\xE0\xB2\xA5\xE0\xB3\x86.epub\n</A>"
      "<a href=\"https://docs.google.com/document/d/" + ID_C + "/edit\">A Google Doc</a>"
      "<a href=\"https://drive.google.com/drive/folders/" + ID_C + "\">Subfolder</a>"
      "</div></body></html>";
  const Files expected = {{ID_A, "Tom & Huck's \"Trip\".epub"}, {ID_B, "\xE0\xB2\x95\xE0\xB2\xA5\xE0\xB3\x86.epub"}};
  for (const size_t chunk : {size_t{1}, size_t{7}, size_t{1460}, html.size()}) {
    check(parse(html, chunk) == expected, "listing");
  }
  check(parse("<html><body>Sign in</body></html>", 5).empty(), "page with no files");
}

void testEndOfListing() {
  DriveFolder::ListingParser parser([](const std::string&, const std::string&) {});
  const std::string page = "<html><script>'</html>'</script><body></body></html";
  parser.feed(page.data(), page.size());
  check(!parser.reachedEnd(), "page not finished");
  parser.feed(">\n", 2);
  check(parser.reachedEnd(), "page finished");
}

void testDownloads() {
  using namespace DriveFolder;
  check(isSupportedBook("A.epub") && isSupportedBook("A.EPUB") && isSupportedBook("n.txt"), "supported");
  check(!isSupportedBook("A.pdf") && !isSupportedBook("epub") && !isSupportedBook(".epub"), "unsupported");
  check(looksLikeWebPage("<!DOCTYPE html><html>") && looksLikeWebPage("\n <HTML lang=en>"), "web page");
  check(!looksLikeWebPage("Once upon a time"), "text");
  check(matchesBookType("a.epub", std::string("PK\x03\x04rest")), "epub");
  check(!matchesBookType("a.epub", "Once") && !matchesBookType("a.txt", "<!doctype html>"), "wrong content");
  check(matchesBookType("a.txt", "Once") && !matchesBookType("a.txt", ""), "text file");
}
}  // namespace

int main() {
  testFolderId();
  testListing();
  testEndOfListing();
  testDownloads();
  printf(failures == 0 ? "All Drive folder tests passed\n" : "%d Drive folder tests failed\n", failures);
  return failures == 0 ? 0 : 1;
}
