#pragma once

#include <functional>
#include <string>
#include <vector>

// The record of what Setup wrote, kept beside it in the game folder, and the
// rules uninstall and update follow. Paths are UTF-8, relative to the game
// folder. Read refuses any path that could reach outside that folder, so a
// damaged or edited manifest can never aim a delete elsewhere.
namespace InstallManifest
{
    enum class Kind
    {
        File,   //written by Setup: removed on uninstall if unchanged
        Kept,   //was there before the install, identical or newer: never removed
        Folder, //created by Setup: removed on uninstall if empty
        Backup, //a different file that was there before, moved under BackupPathFor: put back on uninstall
    };

    struct Entry
    {
        Kind eKind = Kind::File;
        std::string sHash; //SHA-256, hex; empty for a folder
        std::string sPath;
    };

    struct Manifest
    {
        std::string sVersion;
        std::string sLauncher; //the installed launcher, e.g. "System\Deus Ex Gamepad Overhaul.exe"
        std::vector<Entry> Entries;
    };

    enum class Action
    {
        Delete,
        KeepChanged, //the player or another mod changed it since: leave it and say so
        AlreadyGone,
        KeepNotOurs,
        InUse,       //there but unreadable, so a program holds it: uninstall can't finish yet
    };

    struct FileState
    {
        bool bExists = false;
        std::string sHash;
        bool bReadable = true; //false when it exists but couldn't be read to hash
    };

    std::string Write(const Manifest& M);
    bool Read(const std::string& sText, Manifest& Out, std::string& sError);

    //What uninstall does with one file entry, given the file as it is now.
    Action Decide(const Entry& E, const FileState& Now);

    //The record an uninstall leaves when some files couldn't be removed or put
    //back: the entries for KeepPaths (those files, and any left because they
    //changed, so the next run still reports them), their backups and the
    //folders, so running uninstall again finishes the job. Files that were
    //there before the install drop out; nothing removes them.
    Manifest Leftover(const Manifest& M, const std::vector<std::string>& KeepPaths);

    //Files the old install wrote that the new one doesn't: an update removes them if unchanged.
    std::vector<Entry> Dropped(const Manifest& Old, const Manifest& New);

    //A relative path that stays inside the folder it is relative to.
    bool IsContainedPath(const std::string& sPath);

    //Where Setup keeps a file it replaced: "Gamepad Overhaul\backup\<path>".
    std::string BackupPathFor(const std::string& sPath);

    enum class Step
    {
        DeleteFile,
        KeepChanged,   //changed since the install: left, and its backup with it
        KeepNotOurs,
        AlreadyGone,
        InUse,         //left for another try
        RestoreBackup, //move sFrom back to sPath
        RemoveFolder,  //only if empty
    };

    struct PlannedStep
    {
        Step eStep = Step::DeleteFile;
        std::string sPath;
        std::string sFrom; //the backup, for RestoreBackup
    };

    //Uninstall's steps in order: each file, then the backups put back, then
    //the folders Setup made, deepest first. Setup's own folder, which holds
    //Setup and this manifest, is the caller's to remove last.
    std::vector<PlannedStep> PlanUninstall(const Manifest& M, const std::function<FileState(const std::string&)>& StateOf);
}
