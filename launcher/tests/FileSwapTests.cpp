#include "doctest.h"
#include "FileSwap.h"

#include <map>
#include <string>
#include <vector>

// A fake folder: path -> contents, with one move and one delete set to fail.
namespace
{
    struct CFakeDisk
    {
        std::map<std::wstring, std::string> Files;
        std::wstring sFailMoveFrom; //a move from this path fails
        std::wstring sFailDelete;   //deleting this path fails
        int MovesLeft = -1;         //when it reaches 0, every move fails, as if Setup were killed

        FileSwap::Ops Ops()
        {
            FileSwap::Ops O;
            O.Move = [this](const std::wstring& sFrom, const std::wstring& sTo)
            {
                if (MovesLeft == 0 || sFrom == sFailMoveFrom || !Files.count(sFrom))
                    return false;
                if (MovesLeft > 0)
                    --MovesLeft;
                Files[sTo] = Files[sFrom];
                Files.erase(sFrom);
                return true;
            };
            O.Delete = [this](const std::wstring& s) { return s != sFailDelete && Files.erase(s) > 0; };
            O.Exists = [this](const std::wstring& s) { return Files.count(s) > 0; };
            return O;
        }
    };

    using FileSwap::Leftover;

    FileSwap::Target Do(const wchar_t* pszPath, Leftover eDo)
    {
        FileSwap::Target T;
        T.sPath = pszPath;
        T.eDo = eDo;
        return T;
    }

    //The fake disk's contents stand in for hashes.
    FileSwap::Seen SeenOn(const CFakeDisk& Disk, const std::wstring& sPath)
    {
        FileSwap::Seen S;
        const auto It = Disk.Files.find(sPath);
        S.bExists = It != Disk.Files.end();
        S.bRead = S.bExists;
        S.sHash = S.bExists ? It->second : std::string();
        return S;
    }

    FileSwap::Seen File(const char* pszHash)
    {
        FileSwap::Seen S;
        S.bExists = S.bRead = true;
        S.sHash = pszHash;
        return S;
    }

    FileSwap::Seen Unreadable()
    {
        FileSwap::Seen S;
        S.bExists = true;
        return S;
    }

    //A target with no install record naming it.
    FileSwap::LeftoverFacts Unrecorded(FileSwap::Seen Target, FileSwap::Seen Aside, FileSwap::Seen Backup)
    {
        FileSwap::LeftoverFacts F;
        F.Target = Target;
        F.Aside = Aside;
        F.Backup = Backup;
        return F;
    }

    //A target the record lists as Setup's, with that hash and whether it keeps a backup of an original.
    FileSwap::LeftoverFacts Recorded(const char* pszHash, bool bBackup, FileSwap::Seen Target, FileSwap::Seen Aside,
                                     FileSwap::Seen Backup)
    {
        FileSwap::LeftoverFacts F = Unrecorded(Target, Aside, Backup);
        F.bRecordedOurs = true;
        F.sRecordedHash = pszHash;
        F.bRecordedBackup = bBackup;
        return F;
    }

    //The same facts, with what this install would write to the target.
    FileSwap::LeftoverFacts Writing(FileSwap::LeftoverFacts F, const char* pszPayloadHash)
    {
        F.sPayloadHash = pszPayloadHash;
        return F;
    }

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

TEST_CASE("FileSwap counts a new file it couldn't remove again as not undone")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}, {L"B.dxgo-new", "new B"}, {L"C.dxgo-new", "new C"}};
    std::vector<FileSwap::Item> Items(3);
    Items[0].sTarget = L"A";
    Items[0].bHadOld = true;
    Items[1].sTarget = L"B";
    Items[2].sTarget = L"C";
    Disk.sFailMoveFrom = L"C.dxgo-new";
    Disk.sFailDelete = L"B"; //the new B is in place and won't go
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 1);
    CHECK(Disk.Files[L"A"] == "old A");
    CHECK(Items[1].bCommitted); //marked, so Setup can name the file left behind
    CHECK_FALSE(Items[0].bCommitted);
}

TEST_CASE("FileSwap counts a replacement it couldn't remove, even when the original then goes back over it")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}, {L"B.dxgo-new", "new B"}};
    std::vector<FileSwap::Item> Items(2);
    Items[0].sTarget = L"A";
    Items[0].bHadOld = true;
    Items[1].sTarget = L"B";
    Disk.sFailMoveFrom = L"B.dxgo-new";
    Disk.sFailDelete = L"A"; //the move back replaces it, so A still ends up as the original
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    CHECK(Disk.Files[L"A"] == "old A");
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

TEST_CASE("FileSwap::Recover puts the game's files back at every point a first install can be killed")
{
    //A and C replace files that were there, and Setup keeps a backup of each; B is new. Five moves in all.
    for (int Kill = 0; Kill < 5; ++Kill)
    {
        CAPTURE(Kill);
        CFakeDisk Disk;
        Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}, {L"B.dxgo-new", "new B"},
                      {L"C", "old C"}, {L"C.dxgo-new", "new C"}, {L"backup\\A", "old A"}, {L"backup\\C", "old C"}};
        std::vector<FileSwap::Item> Items(3);
        Items[0].sTarget = L"A";
        Items[0].bHadOld = true;
        Items[1].sTarget = L"B";
        Items[2].sTarget = L"C";
        Items[2].bHadOld = true;
        Disk.MovesLeft = Kill;
        CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops())); //killed: no rollback, no Finish
        if (Kill == 1) //between A's two moves
            CHECK((!Disk.Files.count(L"A") && Disk.Files[L"A.dxgo-old"] == "old A" && Disk.Files.count(L"A.dxgo-new")));
        if (Kill == 2) //after A's second move
            CHECK((Disk.Files[L"A"] == "new A" && Disk.Files[L"A.dxgo-old"] == "old A"));
        if (Kill == 3) //A and B done, C not started
            CHECK((Disk.Files[L"B"] == "new B" && Disk.Files[L"C"] == "old C" && !Disk.Files.count(L"C.dxgo-old")));

        //Setup runs again with no install record yet, and judges each target from what is on disk.
        Disk.MovesLeft = -1;
        std::vector<FileSwap::Target> Targets;
        for (const std::wstring s : {L"A", L"B", L"C"})
        {
            const std::string sPayload = "new " + std::string(1, static_cast<char>(s[0]));
            Targets.push_back(Do(s.c_str(), FileSwap::Judge(Writing(Unrecorded(SeenOn(Disk, s), SeenOn(Disk, s + L".dxgo-old"),
                                                                               SeenOn(Disk, L"backup\\" + s)),
                                                                    sPayload.c_str()))));
        }
        CHECK(FileSwap::Recover(Targets, Disk.Ops()).empty());
        CHECK(Disk.Files[L"A"] == "old A");
        CHECK(Disk.Files[L"C"] == "old C");
        CHECK(Disk.Files.count(L"A.dxgo-old") == 0);
        CHECK(Disk.Files.count(L"C.dxgo-old") == 0);

        //The rerun stages and swaps as usual, and finishes clean.
        Disk.Files[L"A.dxgo-new"] = "new A";
        Disk.Files[L"B.dxgo-new"] = "new B";
        Disk.Files[L"C.dxgo-new"] = "new C";
        std::vector<FileSwap::Item> Again(3);
        Again[0].sTarget = L"A";
        Again[0].bHadOld = true;
        Again[1].sTarget = L"B";
        Again[1].bHadOld = Disk.Files.count(L"B") > 0;
        Again[2].sTarget = L"C";
        Again[2].bHadOld = true;
        REQUIRE(FileSwap::Commit(Again, Disk.Ops()));
        CHECK(Disk.Files[L"A.dxgo-old"] == "old A"); //the true original went aside, not Setup's own file
        FileSwap::Finish(Again, Disk.Ops());
        const std::map<std::wstring, std::string> Expected = {{L"A", "new A"}, {L"B", "new B"}, {L"C", "new C"},
                                                              {L"backup\\A", "old A"}, {L"backup\\C", "old C"}};
        CHECK(Disk.Files == Expected);
    }
}

TEST_CASE("FileSwap::Recover leaves a target alone when only its staged copy is left")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "old A"}, {L"A.dxgo-new", "new A"}};
    const auto Before = Disk.Files;
    CHECK(FileSwap::Recover({Do(L"A", Leftover::Keep)}, Disk.Ops()).empty());
    CHECK(Disk.Files == Before);
}

TEST_CASE("FileSwap::Recover changes nothing on a complete install")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "v1"}, {L"B", "v1 B"}};
    const auto Before = Disk.Files;
    CHECK(FileSwap::Recover({Do(L"A", Leftover::Delete), Do(L"B", Leftover::PutBack)}, Disk.Ops()).empty());
    CHECK(Disk.Files == Before);
}

TEST_CASE("FileSwap::Recover changes nothing when any leftover has to stay")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "new A"}, {L"A.dxgo-old", "old A"}, {L"B", "new B"}, {L"B.dxgo-old", "old B"}};
    const auto Before = Disk.Files;
    const std::vector<std::wstring> Stuck = FileSwap::Recover({Do(L"A", Leftover::PutBack), Do(L"B", Leftover::Keep)}, Disk.Ops());
    REQUIRE(Stuck.size() == 1);
    CHECK(Stuck[0] == L"B");
    CHECK(Disk.Files == Before);
}

TEST_CASE("FileSwap::Recover reports an original it couldn't put back and leaves it on disk")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "new A"}, {L"A.dxgo-old", "old A"}, {L"B", "new B"}, {L"B.dxgo-old", "old B"}};
    Disk.sFailMoveFrom = L"A.dxgo-old";
    const std::vector<std::wstring> Stuck = FileSwap::Recover({Do(L"A", Leftover::PutBack), Do(L"B", Leftover::PutBack)}, Disk.Ops());
    REQUIRE(Stuck.size() == 1);
    CHECK(Stuck[0] == L"A");
    CHECK(Disk.Files[L"A.dxgo-old"] == "old A");
    CHECK(Disk.Files[L"B"] == "old B"); //the others are still put back
}

TEST_CASE("FileSwap::Recover reports a leftover it couldn't delete")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "v2"}, {L"A.dxgo-old", "v1"}};
    Disk.sFailDelete = L"A.dxgo-old";
    const std::vector<std::wstring> Stuck = FileSwap::Recover({Do(L"A", Leftover::Delete)}, Disk.Ops());
    REQUIRE(Stuck.size() == 1);
    CHECK(Stuck[0] == L"A");
}

TEST_CASE("FileSwap::Judge puts back an original whose backup matches, over Setup's half-installed file")
{
    CHECK(FileSwap::Judge(Writing(Unrecorded(File("new"), File("orig"), File("orig")), "new")) == Leftover::PutBack);
    FileSwap::Seen None;
    CHECK(FileSwap::Judge(Unrecorded(None, File("orig"), File("orig"))) == Leftover::PutBack); //stopped between the moves
}

TEST_CASE("FileSwap::Judge never puts an original back over a third file it can't prove is Setup's")
{
    //Someone put another file in place after the interruption: it is neither the original nor this install's.
    CHECK(FileSwap::Judge(Writing(Unrecorded(File("another"), File("orig"), File("orig")), "new")) == Leftover::Keep);
    //A different Setup build was interrupted: its file isn't what this install would write.
    CHECK(FileSwap::Judge(Unrecorded(File("new"), File("orig"), File("orig"))) == Leftover::Keep);
    CHECK(FileSwap::Judge(Writing(Unrecorded(Unreadable(), File("orig"), File("orig")), "new")) == Leftover::Keep);
}

TEST_CASE("FileSwap::Judge deletes a leftover identical to the file in place")
{
    CHECK(FileSwap::Judge(Unrecorded(File("orig"), File("orig"), FileSwap::Seen())) == Leftover::Delete);
}

TEST_CASE("FileSwap::Judge keeps a leftover with no record or backup to prove it is Setup's")
{
    FileSwap::Seen None;
    //After an uninstall: the record and backup are gone, and the original is back in place.
    CHECK(FileSwap::Judge(Unrecorded(File("orig"), File("Setup's v1"), None)) == Leftover::Keep);
    //After an uninstall that removed Setup's file: nothing in place, and no proof the leftover is Setup's.
    CHECK(FileSwap::Judge(Unrecorded(None, File("Setup's v1"), None)) == Leftover::Keep);
    //The backup was deleted after an interrupted first install: the leftover may be the only original.
    CHECK(FileSwap::Judge(Unrecorded(File("new"), File("orig"), None)) == Leftover::Keep);
    //A backup that doesn't match.
    CHECK(FileSwap::Judge(Unrecorded(File("new"), File("orig"), File("other"))) == Leftover::Keep);
}

TEST_CASE("FileSwap::Judge keeps a leftover when a hash it needs couldn't be read")
{
    CHECK(FileSwap::Judge(Unrecorded(File("new"), Unreadable(), File("orig"))) == Leftover::Keep);
    CHECK(FileSwap::Judge(Unrecorded(File("new"), File("orig"), Unreadable())) == Leftover::Keep);
    CHECK(FileSwap::Judge(Unrecorded(Unreadable(), File("orig"), FileSwap::Seen())) == Leftover::Keep);
    CHECK(FileSwap::Judge(Recorded("v2", true, Unreadable(), File("v1"), File("orig"))) == Leftover::Keep);
    CHECK(FileSwap::Judge(Recorded("v2", true, File("edited"), Unreadable(), FileSwap::Seen())) == Leftover::Keep);
}

TEST_CASE("FileSwap::Judge deletes what a finished swap left, when the record names the file in place")
{
    CHECK(FileSwap::Judge(Recorded("v2", true, File("v2"), File("v1"), File("orig"))) == Leftover::Delete);
    CHECK(FileSwap::Judge(Recorded("v2", false, File("v2"), File("v1"), FileSwap::Seen())) == Leftover::Delete);
}

TEST_CASE("FileSwap::Judge puts back Setup's file from an update stopped partway")
{
    //The record is the old one: it names v1, which sits aside, and v2 is in place or not yet.
    CHECK(FileSwap::Judge(Writing(Recorded("v1", true, File("v2"), File("v1"), FileSwap::Seen()), "v2")) == Leftover::PutBack);
    CHECK(FileSwap::Judge(Recorded("v1", false, FileSwap::Seen(), File("v1"), FileSwap::Seen())) == Leftover::PutBack);
    //A different Setup build was interrupted: its v2 isn't what this install would write.
    CHECK(FileSwap::Judge(Writing(Recorded("v1", true, File("v2"), File("v1"), FileSwap::Seen()), "v3")) == Leftover::Keep);
}

TEST_CASE("FileSwap::Judge keeps the leftover when the Setup file in place was changed")
{
    //The player changed Setup's file, so neither the record nor this install's payload vouches for it.
    CHECK(FileSwap::Judge(Writing(Recorded("v2", false, File("edited"), File("v1"), FileSwap::Seen()), "v3")) == Leftover::Keep);
    CHECK(FileSwap::Judge(Writing(Recorded("v2", true, File("edited"), File("orig"), File("orig")), "v3")) == Leftover::Keep);
    //An original was there once and its backup is gone: the leftover may be the only copy.
    CHECK(FileSwap::Judge(Writing(Recorded("v2", true, File("v3"), File("orig"), FileSwap::Seen()), "v3")) == Leftover::Keep);
}

TEST_CASE("FileSwap::JudgeRecord puts the old record back only when its swap stopped between the record's moves")
{
    CHECK(FileSwap::JudgeRecord(true, false) == Leftover::Delete);
    CHECK(FileSwap::JudgeRecord(true, true) == Leftover::Delete);
    CHECK(FileSwap::JudgeRecord(false, true) == Leftover::PutBack);
    //No record and no new one staged: a stale record from before an uninstall, never put back as the live one.
    CHECK(FileSwap::JudgeRecord(false, false) == Leftover::Keep);
}

TEST_CASE("FileSwap::JudgeOwnCopy clears Setup's own old copy")
{
    CHECK(FileSwap::JudgeOwnCopy(true) == Leftover::Delete);
    CHECK(FileSwap::JudgeOwnCopy(false) == Leftover::PutBack);
}

TEST_CASE("FileSwap recovers an update at every point it can be killed, record and Setup's copy included")
{
    //v1 is installed: A replaced an original, kept in backup; B had none; S is Setup's copy; M is the record,
    //which goes in last. The update stages v2 of each, eight moves in all.
    const std::map<std::wstring, std::string> Installed = {{L"A", "v1 A"}, {L"B", "v1 B"}, {L"S", "setup v1"},
                                                           {L"M", "record v1"}, {L"backup\\A", "orig A"}};
    const wchar_t* const Order[] = {L"A", L"B", L"S", L"M"};
    for (int Kill = 0; Kill < 8; ++Kill)
    {
        CAPTURE(Kill);
        CFakeDisk Disk;
        Disk.Files = Installed;
        std::vector<FileSwap::Item> Items;
        for (const wchar_t* psz : Order)
        {
            Disk.Files[std::wstring(psz) + L".dxgo-new"] = "v2 " + std::string(1, static_cast<char>(psz[0]));
            FileSwap::Item I;
            I.sTarget = psz;
            I.bHadOld = true;
            Items.push_back(I);
        }
        Disk.MovesLeft = Kill;
        CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops())); //killed: no rollback, no Finish
        if (Kill == 7) //between the record's two moves
            CHECK((!Disk.Files.count(L"M") && Disk.Files.count(L"M.dxgo-old") && Disk.Files.count(L"M.dxgo-new")));

        //Setup runs again. Whatever it reads as the record is v1's, so it judges the items with v1's facts.
        Disk.MovesLeft = -1;
        std::vector<FileSwap::Target> Targets;
        if (Disk.Files.count(L"M.dxgo-old"))
            Targets.push_back(Do(L"M", FileSwap::JudgeRecord(Disk.Files.count(L"M") > 0, Disk.Files.count(L"M.dxgo-new") > 0)));
        if (Disk.Files.count(L"S.dxgo-old"))
            Targets.push_back(Do(L"S", FileSwap::JudgeOwnCopy(Disk.Files.count(L"S") > 0)));
        for (const auto& Item : {std::make_pair(L"A", true), std::make_pair(L"B", false)})
        {
            const std::wstring s = Item.first;
            if (!Disk.Files.count(s + L".dxgo-old"))
                continue;
            const std::string sV1 = "v1 " + std::string(1, static_cast<char>(s[0]));
            const std::string sV2 = "v2 " + std::string(1, static_cast<char>(s[0]));
            Targets.push_back(Do(s.c_str(), FileSwap::Judge(Writing(Recorded(sV1.c_str(), Item.second, SeenOn(Disk, s),
                                                                             SeenOn(Disk, s + L".dxgo-old"), SeenOn(Disk, L"backup\\" + s)),
                                                                    sV2.c_str()))));
        }
        CHECK(FileSwap::Recover(Targets, Disk.Ops()).empty());
        //v1 is whole again, the record with it; Setup's copy may be either version, and nothing is left aside.
        CHECK(Disk.Files[L"A"] == "v1 A");
        CHECK(Disk.Files[L"B"] == "v1 B");
        CHECK(Disk.Files[L"M"] == "record v1");
        CHECK((Disk.Files[L"S"] == "setup v1" || Disk.Files[L"S"] == "v2 S"));
        CHECK(Disk.Files[L"backup\\A"] == "orig A");
        for (const wchar_t* psz : Order)
            CHECK(Disk.Files.count(std::wstring(psz) + L".dxgo-old") == 0);

        //The rerun stages and swaps as usual, and finishes clean.
        std::vector<FileSwap::Item> Again;
        for (const wchar_t* psz : Order)
        {
            Disk.Files[std::wstring(psz) + L".dxgo-new"] = "v2 " + std::string(1, static_cast<char>(psz[0]));
            FileSwap::Item I;
            I.sTarget = psz;
            I.bHadOld = true;
            Again.push_back(I);
        }
        REQUIRE(FileSwap::Commit(Again, Disk.Ops()));
        FileSwap::Finish(Again, Disk.Ops());
        const std::map<std::wstring, std::string> Expected = {{L"A", "v2 A"}, {L"B", "v2 B"}, {L"S", "v2 S"},
                                                              {L"M", "v2 M"}, {L"backup\\A", "orig A"}};
        CHECK(Disk.Files == Expected);
    }
}

TEST_CASE("FileSwap never moves a file onto a .dxgo-old it didn't make")
{
    CFakeDisk Disk;
    Disk.Files = {{L"A", "new A from before"}, {L"A.dxgo-old", "old A"}, {L"A.dxgo-new", "new A"}};
    std::vector<FileSwap::Item> Items(1);
    Items[0].sTarget = L"A";
    Items[0].bHadOld = true;
    CHECK_FALSE(FileSwap::Commit(Items, Disk.Ops()));
    CHECK(FileSwap::RollBack(Items, Disk.Ops()) == 0);
    const std::map<std::wstring, std::string> Expected = {{L"A", "new A from before"}, {L"A.dxgo-old", "old A"}};
    CHECK(Disk.Files == Expected);
}
