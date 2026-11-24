#include "doctest.h"
#include "FileSwap.h"

#include <map>
#include <string>
#include <vector>

// A fake folder: path -> contents, with one move set to fail.
namespace
{
    struct CFakeDisk
    {
        std::map<std::wstring, std::string> Files;
        std::wstring sFailMoveFrom; //a move from this path fails

        FileSwap::Ops Ops()
        {
            FileSwap::Ops O;
            O.Move = [this](const std::wstring& sFrom, const std::wstring& sTo)
            {
                if (sFrom == sFailMoveFrom || !Files.count(sFrom))
                    return false;
                Files[sTo] = Files[sFrom];
                Files.erase(sFrom);
                return true;
            };
            O.Delete = [this](const std::wstring& s) { return Files.erase(s) > 0; };
            return O;
        }
    };

    std::vector<FileSwap::Item> TwoItems(CFakeDisk& Disk)
    {
        //A replaces a file that was there; B is new.
        Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}, {L"B.dxgo-new", "new B"}};
        std::vector<FileSwap::Item> Items(2);
        Items[0].sTarget = L"A";
        Items[0].bHadOld = true;
        Items[1].sTarget = L"B";
        return Items;
    }
}

TEST_CASE("FileSwap puts every staged file in place and keeps the old one until Finish")
{
    CFakeDisk Disk;
    std::vector<FileSwap::Item> Items = TwoItems(Disk);
    REQUIRE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(Disk.Files[L"A"] == "new A");
    CHECK(Disk.Files[L"B"] == "new B");
    CHECK(Disk.Files[L"A.dxgo-old"] == "old A");
    FileSwap::Finish(Items, Disk.Ops());
    CHECK(Disk.Files.count(L"A.dxgo-old") == 0);
    CHECK(Disk.Files.size() == 2);
}

TEST_CASE("FileSwap puts the original back when its replacement can't be moved in")
{
    CFakeDisk Disk;
    std::vector<FileSwap::Item> Items = TwoItems(Disk);
    Disk.sFailMoveFrom = L"A.dxgo-new"; //the old file is already moved aside when this fails
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    const std::map<std::wstring, std::string> Expected = {{L"A", "old A"}};
    CHECK(Disk.Files == Expected);
}

TEST_CASE("FileSwap undoes the files already swapped when a later one fails")
{
    CFakeDisk Disk;
    std::vector<FileSwap::Item> Items = TwoItems(Disk);
    Disk.sFailMoveFrom = L"B.dxgo-new";
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    const std::map<std::wstring, std::string> Expected = {{L"A", "old A"}};
    CHECK(Disk.Files == Expected);
}

TEST_CASE("FileSwap removes a new file already in place when a later one fails")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}, {L"B.dxgo-new", "new B"}, {L"C.dxgo-new", "new C"}};
    std::vector<FileSwap::Item> Items(3);
    Items[0].sTarget = L"A";
    Items[0].bHadOld = true;
    Items[1].sTarget = L"B"; //new, and in place before C fails
    Items[2].sTarget = L"C";
    Disk.sFailMoveFrom = L"C.dxgo-new";
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(Disk.Files.count(L"B") == 1);
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    const std::map<std::wstring, std::string> Expected = {{L"A", "old A"}};
    CHECK(Disk.Files == Expected);
}

TEST_CASE("FileSwap leaves a file untouched when it can't even be moved aside")
{
    CFakeDisk Disk;
    std::vector<FileSwap::Item> Items = TwoItems(Disk);
    Disk.sFailMoveFrom = L"A";
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    const std::map<std::wstring, std::string> Expected = {{L"A", "old A"}};
    CHECK(Disk.Files == Expected);
}

TEST_CASE("FileSwap reports a rollback that couldn't put an original back")
{
    CFakeDisk Disk;
    std::vector<FileSwap::Item> Items = TwoItems(Disk);
    Disk.sFailMoveFrom = L"A.dxgo-new";
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    Disk.sFailMoveFrom = L"A.dxgo-old"; //and the restore fails too
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 1);
    CHECK(Disk.Files[L"A.dxgo-old"] == "old A"); //the original is still on disk, under its aside name
}
