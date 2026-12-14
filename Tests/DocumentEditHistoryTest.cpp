#include "doctest/doctest.h"

#include "documents/AniDocument.h"
#include "documents/BoxDocument.h"
#include "documents/MotionDocument.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
namespace fs = std::filesystem;

class TempDir
{
public:
    TempDir()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_path = fs::temp_directory_path() / ("axf_edit_history_test_" + std::to_string(stamp));
        REQUIRE(fs::create_directory(m_path));
    }
    ~TempDir()
    {
        std::error_code error;
        fs::remove_all(m_path, error);
    }
    fs::path file(const char* name) const { return m_path / name; }

private:
    fs::path m_path;
};

struct MotionCase
{
    using Document = editor::MotionDocument;
    static constexpr auto fileName = "test.motion";
    static constexpr auto json =
        R"({"type":"motion","version":1,"motions":[{"name":"idle","animations":[)"
        R"({"id":"a","type":"spine","source":"hero.skel","box":"idle.box","tag":"original"}]}]})";
    static std::string& value(Document& doc) { return doc.data().motions.at(0).animations.at(0).tag; }
};

struct BoxCase
{
    using Document = editor::BoxDocument;
    static constexpr auto fileName = "test.box";
    static constexpr auto json =
        R"({"type":"combat","version":1,"duration":100,"preview":{"kind":"none","path":"","atlasPath":"",)"
        R"("animation":""},"tracks":[{"name":"original","kind":"damage","keys":[{"timeMs":0,"box":null}]}],)"
        R"("events":[]})";
    static std::string& value(Document& doc) { return doc.data().tracks.at(0).name; }
};

struct AniCase
{
    using Document = editor::AniDocument;
    static constexpr auto fileName = "test.ani";
    static constexpr auto json = R"({"version":1,"loop":true,"previewVars":{"skin":"original"},"frames":[]})";
    static std::string& value(Document& doc) { return doc.animation().previewVars.at("skin"); }
};
}  // namespace

TEST_SUITE("DocumentEditHistory")
{
    TEST_CASE_TEMPLATE("edit history and saved state", T, MotionCase, BoxCase, AniCase)
    {
        TempDir dir;
        const fs::path path = dir.file(T::fileName);
        {
            std::ofstream file(path, std::ios::binary);
            file << T::json;
            REQUIRE(file.good());
        }
        typename T::Document doc;
        REQUIRE_MESSAGE(doc.open(path), doc.lastError());
        REQUIRE(T::value(doc) == "original");
        CHECK_FALSE(doc.isDirty());
        CHECK_FALSE(doc.canUndo());
        CHECK_FALSE(doc.canRedo());
        const auto revision = doc.revision();

        SUBCASE("a transaction groups live edits and save moves the clean state")
        {
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "preview";
            CHECK_FALSE(doc.beginEditTransaction());
            CHECK(doc.isDirty());
            CHECK(doc.revision() == revision);
            doc.markDirty();
            CHECK(doc.revision() == revision + 1);
            CHECK_FALSE(doc.canUndo());
            T::value(doc) = "final";
            doc.commitEditTransaction();
            CHECK(doc.revision() == revision + 2);
            CHECK(doc.canUndo());
            CHECK(doc.isDirty());
            REQUIRE_MESSAGE(doc.save(), doc.lastError());
            CHECK_FALSE(doc.isDirty());
            CHECK(doc.revision() == revision + 2);

            REQUIRE(doc.undo());
            CHECK(T::value(doc) == "original");
            CHECK(doc.isDirty());
            CHECK_FALSE(doc.canUndo());
            CHECK(doc.canRedo());
            CHECK(doc.revision() == revision + 3);
            REQUIRE(doc.redo());
            CHECK(T::value(doc) == "final");
            CHECK_FALSE(doc.isDirty());
            CHECK_FALSE(doc.canRedo());
            CHECK(doc.revision() == revision + 4);
        }

        SUBCASE("an empty history still cancels the active edit before returning false")
        {
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "draft";
            SUBCASE("undo") { CHECK_FALSE(doc.undo()); }
            SUBCASE("redo") { CHECK_FALSE(doc.redo()); }
            CHECK(T::value(doc) == "original");
            CHECK_FALSE(doc.isDirty());
            CHECK_FALSE(doc.canUndo());
            CHECK_FALSE(doc.canRedo());
            CHECK(doc.revision() == revision + 1);
            CHECK_FALSE(doc.undo());
            CHECK_FALSE(doc.redo());
            CHECK(doc.revision() == revision + 1);
            REQUIRE(doc.beginEditTransaction());
            doc.cancelEditTransaction();
            CHECK(doc.revision() == revision + 2);
        }

        SUBCASE("undo and redo discard drafts before recording the opposite history entry")
        {
            T::value(doc) = "committed";
            doc.markDirty();
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "undo draft";
            REQUIRE(doc.undo());
            CHECK(doc.revision() == revision + 3);
            CHECK(T::value(doc) == "original");
            CHECK_FALSE(doc.isDirty());
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "redo draft";
            REQUIRE(doc.redo());
            CHECK(doc.revision() == revision + 5);
            CHECK(T::value(doc) == "committed");
            CHECK(doc.isDirty());
            REQUIRE(doc.undo());
            CHECK(T::value(doc) == "original");
            CHECK_FALSE(doc.isDirty());
        }

        SUBCASE("unchanged edits retain redo until a changed commit branches history")
        {
            T::value(doc) = "first";
            doc.markDirty();
            doc.markDirty();
            CHECK(doc.revision() == revision + 1);
            REQUIRE(doc.undo());
            doc.markDirty();
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "temporary";
            T::value(doc) = "original";
            doc.commitEditTransaction();
            CHECK(doc.revision() == revision + 2);
            CHECK_FALSE(doc.isDirty());
            CHECK_FALSE(doc.canUndo());
            CHECK(doc.canRedo());
            REQUIRE(doc.redo());
            CHECK(T::value(doc) == "first");
            REQUIRE(doc.undo());
            REQUIRE(doc.beginEditTransaction());
            T::value(doc) = "second";
            doc.commitEditTransaction();
            CHECK(doc.revision() == revision + 5);
            CHECK(doc.isDirty());
            CHECK_FALSE(doc.canRedo());
            CHECK_FALSE(doc.redo());
            REQUIRE(doc.undo());
            CHECK(T::value(doc) == "original");
            CHECK_FALSE(doc.isDirty());
        }

        SUBCASE("only the most recent 100 edits can be undone and replayed")
        {
            for (int i = 1; i <= 101; ++i)
            {
                T::value(doc) = std::to_string(i);
                doc.markDirty();
            }
            for (int i = 100; i >= 1; --i)
            {
                REQUIRE(doc.undo());
                CHECK(T::value(doc) == std::to_string(i));
            }
            CHECK_FALSE(doc.canUndo());
            CHECK_FALSE(doc.undo());
            CHECK(doc.isDirty());
            CHECK(doc.revision() == revision + 201);
            for (int i = 2; i <= 101; ++i)
            {
                REQUIRE(doc.redo());
                CHECK(T::value(doc) == std::to_string(i));
            }
            CHECK_FALSE(doc.canRedo());
            CHECK_FALSE(doc.redo());
            CHECK(doc.revision() == revision + 301);
        }
    }
}
