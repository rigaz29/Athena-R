/* The copies of the two games' saves (saves.h). */
#include "saves.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
namespace fs = std::filesystem;

static const char* const k_dirs[SAVES_GAMES] = { "BCUS98229_GOW1", "BCUS98229_GOW2" };

/* The runtime's folders: <hdd0>/home/00000001/savedata/<dir> and savedata_backup/<dir>/<YYYYMMDD-HHMMSS>. */
static fs::path home(void)
{
    const char* hdd0 = getenv("PS3_HDD0_ROOT");
    return fs::path(hdd0 && *hdd0 ? hdd0 : ".") / "home" / "00000001";
}
static fs::path live_dir(int which) { return home() / "savedata" / k_dirs[which]; }
static fs::path copies_dir(int which) { return home() / "savedata_backup" / k_dirs[which]; }

static std::vector<std::string> names(const fs::path& dir)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path().filename().string());
    std::sort(out.begin(), out.end());
    return out;
}

static bool same_file(const fs::path& a, const fs::path& b)
{
    std::error_code ea, eb;
    if (fs::file_size(a, ea) != fs::file_size(b, eb) || ea || eb) return false;
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    if (!fa || !fb) return false;
    const std::string x((std::istreambuf_iterator<char>(fa)), {}), y((std::istreambuf_iterator<char>(fb)), {});
    return !fa.bad() && !fb.bad() && x == y;
}

static bool same_save(const fs::path& a, const fs::path& b)
{
    const std::vector<std::string> n = names(a);
    if (n.empty() || n != names(b)) return false;
    for (const std::string& f : n)
        if (!same_file(a / f, b / f)) return false;
    return true;
}

/* When the newest of its files was written, 0 for a folder that is no whole save: PARAM.SFO is the last but one to be
 * copied, and both games have a MASTER.BIN. The copies keep the files' times. */
static long long written(const fs::path& dir)
{
    std::error_code ec;
    if (!fs::is_regular_file(dir / "MASTER.BIN", ec) || !fs::is_regular_file(dir / "PARAM.SFO", ec)) return 0;
    long long t = 0;
    for (const std::string& f : names(dir)) {
        struct _stat64 st;
        if (!_stat64((dir / f).string().c_str(), &st)) t = std::max(t, (long long)st.st_mtime);
    }
    return t;
}

std::vector<SaveCopy> athena_saves_read(int which)
{
    std::vector<SaveCopy> out;
    const fs::path live = live_dir(which);
    for (const std::string& n : names(copies_dir(which))) {
        const fs::path dir = copies_dir(which) / n;
        const long long t = n[0] == '.' ? 0 : written(dir);
        if (t && !same_save(dir, live)) out.push_back({ dir.string(), t, 0 });
    }
    std::stable_sort(out.begin(), out.end(), [](const SaveCopy& a, const SaveCopy& b) { return a.when > b.when; });
    std::error_code ec;
    if (fs::is_directory(live, ec)) out.insert(out.begin(), { live.string(), written(live), 1 });
    return out;
}

/* The copy is made whole beside the others first; then two folders change their names. */
int athena_saves_restore(int which, const std::string& copy)
{
    const fs::path live = live_dir(which), root = copies_dir(which), fresh = root / ".restoring";
    std::error_code ec;
    fs::remove_all(fresh, ec);   /* of a try that was cut short */
    fs::create_directories(fresh, ec);
    for (const std::string& f : names(copy)) {
        fs::copy_file(fs::path(copy) / f, fresh / f, ec);   /* with its time */
        if (ec) break;
    }
    if (ec || !same_save(copy, fresh)) {
        fprintf(stderr, "[saves] %s could not be copied: %s\n", copy.c_str(), ec.message().c_str());
        fs::remove_all(fresh, ec);
        return -1;
    }

    fs::path kept;
    if (fs::is_directory(live, ec)) {
        const time_t now = time(NULL);
        struct tm tm;
        char stamp[32] = "0";
        if (!localtime_s(&tm, &now)) strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
        kept = root / stamp;
        for (int k = 2; fs::exists(kept, ec) && k < 100; k++) {
            char again[48];
            snprintf(again, sizeof again, "%s-%02d", stamp, k);
            kept = root / again;
        }
        fs::rename(live, kept, ec);
        if (ec) {
            fprintf(stderr, "[saves] %s could not be moved: %s\n", live.string().c_str(), ec.message().c_str());
            fs::remove_all(fresh, ec);
            return -1;
        }
    }
    fs::create_directories(live.parent_path(), ec);
    fs::rename(fresh, live, ec);
    if (ec) {
        fprintf(stderr, "[saves] %s could not be put back: %s\n", copy.c_str(), ec.message().c_str());
        if (!kept.empty()) fs::rename(kept, live, ec);
        return -1;
    }
    fprintf(stderr, "[saves] %s put back; the save before it: %s\n", copy.c_str(), kept.string().c_str());
    return 0;
}
