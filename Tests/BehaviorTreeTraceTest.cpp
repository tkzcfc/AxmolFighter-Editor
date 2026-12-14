#include "doctest/doctest.h"

#include "behavior_tree/BehaviorTreeTrace.h"
#include "mugen/conf/battle/AiTreeDef.h"

#include <cstdlib>
#include <string>
#include <string_view>

namespace
{
constexpr const char* kHeader = "frame\tentity\ttreeId\tnodeId\tbranch\tstatus\n";

void checkStatus(const editor::BehaviorTreeTrace& trace, int node, std::string_view expected)
{
    const char* result = trace.status(node);
    REQUIRE(result != nullptr);
    CHECK(std::string_view(result) == expected);
}
}  // namespace

TEST_SUITE("BehaviorTreeTrace")
{
    TEST_CASE("Optional CLI trace contains records for tree 1")
    {
        const char* path = std::getenv("AX_AI_TREE_TRACE");
        if (!path || !*path)
            return;

        CAPTURE(path);
        editor::BehaviorTreeTrace trace;
        REQUIRE_MESSAGE(trace.load(path, 1), trace.error());
        CHECK_MESSAGE(trace.selectFrame(0), "No records for tree 1 in AX_AI_TREE_TRACE.");
    }

    TEST_CASE("Interleaved rows are isolated by tree, numeric entity and recorded frame")
    {
        editor::BehaviorTreeTrace trace;
        CHECK(trace.status(1) == nullptr);
        const std::string text = std::string(kHeader) +
                                 "400\t2\t7\t1\t-1\tfailure\n"
                                 "3\t10\t7\t1\t-1\trunning\n"
                                 "3\t2\t7\t9001\t0\tskipped\n"
                                 "3\t2\t8\t1\t-1\tfailure\n"
                                 "3\t2\t7\t1\t-1\tsuccess";
        REQUIRE_MESSAGE(trace.parse(text, 7), trace.error());
        checkStatus(trace, 1, "success");
        checkStatus(trace, 9001, "skipped");
        CHECK(trace.status(2) == nullptr);
        REQUIRE(trace.selectFrame(1));
        trace.selectTree(7);
        checkStatus(trace, 1, "failure");
        CHECK(trace.status(9001) == nullptr);
        CHECK_FALSE(trace.selectFrame(2));
        CHECK_FALSE(trace.selectFrame(-1));
        checkStatus(trace, 1, "failure");
        REQUIRE(trace.selectFrame(0));
        checkStatus(trace, 1, "success");
        REQUIRE(trace.selectEntity(1));
        CHECK_FALSE(trace.selectEntity(2));
        CHECK_FALSE(trace.selectFrame(1));
        checkStatus(trace, 1, "running");
        trace.selectTree(8);
        checkStatus(trace, 1, "failure");
        trace.selectTree(9);
        CHECK(trace.status(1) == nullptr);
        CHECK_FALSE(trace.selectEntity(0));
        CHECK_FALSE(trace.selectFrame(0));
        trace.selectTree(7);
        checkStatus(trace, 9001, "skipped");
    }

    TEST_CASE("CRLF and unsigned limits survive input lifetime and same-tree reloads")
    {
        editor::BehaviorTreeTrace trace;
        REQUIRE(trace.parse("frame\tentity\ttreeId\tnodeId\tbranch\tstatus\r\n"
                            "18446744073709551615\t18446744073709551615\t1\t2147483647\t0\trunning\r\n"
                            "4294967295\t18446744073709551615\t1\t2147483647\t0\tfailure\r\n",
                            1));
        checkStatus(trace, 2147483647, "failure");
        REQUIRE(trace.selectFrame(1));
        checkStatus(trace, 2147483647, "running");
        REQUIRE(trace.parse(std::string(kHeader) + "0\t0\t1\t2\t-1\tsuccess\n", 1));
        CHECK(trace.status(2147483647) == nullptr);
        checkStatus(trace, 2, "success");
    }

    TEST_CASE("Branch indices respect the shared AI limit and only non-root nodes can be skipped")
    {
        using mugen::conf::battle::kMaxAiBranches;
        editor::BehaviorTreeTrace trace;
        const auto prefix = std::string(kHeader) + "0\t0\t1\t2\t";
        REQUIRE(trace.parse(prefix + std::to_string(kMaxAiBranches - 1) + "\tskipped", 1));
        checkStatus(trace, 2, "skipped");
        CHECK_FALSE(trace.parse(prefix + std::to_string(kMaxAiBranches) + "\tsuccess", 1));
        CHECK_FALSE(trace.parse(prefix + std::to_string(kMaxAiBranches + 1) + "\trunning", 1));
        CHECK_FALSE(trace.parse(prefix + "-1\tskipped", 1));
        CHECK(trace.error().find("Line 2:") == 0);
        REQUIRE(trace.parse(prefix + "-1\trunning", 1));
    }

    TEST_CASE("A missing or non-exact header and header-only recordings are rejected")
    {
        editor::BehaviorTreeTrace trace;
        CHECK_FALSE(trace.parse("", 1));
        CHECK_FALSE(trace.parse("frame entity treeId nodeId branch status\n0\t0\t1\t1\t-1\tsuccess", 1));
        CHECK_FALSE(trace.parse("Frame\tentity\ttreeId\tnodeId\tbranch\tstatus\n0\t0\t1\t1\t-1\tsuccess", 1));
        CHECK_FALSE(trace.parse(kHeader, 1));
        CHECK_FALSE(trace.error().empty());
    }

    TEST_CASE("Malformed records report their line and clear the previous selection")
    {
        editor::BehaviorTreeTrace trace;
        const auto valid = std::string(kHeader) + "0\t0\t1\t1\t-1\tsuccess\n";
        const char* invalid[] = {
            "\n",
            "0\t0\t1\t2\t0",
            "0\t0\t1\t2\t0\tsuccess\t",
            "-1\t0\t1\t2\t0\tsuccess",
            "18446744073709551616\t0\t1\t2\t0\tsuccess",
            "0\t-1\t1\t2\t0\tsuccess",
            "0\t18446744073709551616\t1\t2\t0\tsuccess",
            "0\t1x\t1\t2\t0\tsuccess",
            "0\t0\t0\t2\t0\tsuccess",
            "0\t0\t1\t0\t0\tsuccess",
            "0\t0\t1\t2147483648\t0\tsuccess",
            "0\t0\t1\t2\t-2\tsuccess",
            "0\t0\t1\t2\t\tsuccess",
            "0\t0\t1\t2\t0\tSuccess",
            "0\t0\t1\t2\t0\trunning ",
            "0\t0\t1\t1\t-1\tfailure",
        };
        for (const char* row : invalid)
        {
            CAPTURE(row);
            REQUIRE(trace.parse(valid, 1));
            CHECK(trace.error().empty());
            CHECK_FALSE(trace.parse(valid + row, 1));
            CHECK(trace.error().find("Line 3:") == 0);
            CHECK(trace.status(1) == nullptr);
            trace.selectTree(1);
            CHECK_FALSE(trace.selectFrame(0));
        }
    }
}
