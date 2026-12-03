//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "diagnostics.h"
#include "util/error.h"
#include "util/string.h"
#include "util/string_types.h"
#include "util/textstreamwriter.h"

namespace AGSBuild
{

using String = AGS::Common::String;
using HError = AGS::Common::HError;

enum class TaskState
{
    Pending,
    Running,
    Success,
    Failure,
    Cancelled
};

class Task;
class PipedProcess;
class ProcessArgs;

class ITaskManager
{
public:
    virtual ~ITaskManager() {}

    // Adds new task to the list. Is safe to execute while the TaskManager is running tasks.
    virtual void AddTask(std::unique_ptr<Task> &&task) = 0;
};

struct TaskInput
{
    // Name of the input providing task, basically a prerequisite
    String OutputTask;
    // Provider task's output index (where to get data from), UINT32_MAX means NONE
    uint32_t OutputIndex = UINT32_MAX;
    // This task's input index (where to put data to), UINT32_MAX means NONE
    uint32_t InputIndex = UINT32_MAX;

    TaskInput(const String &out_task, uint32_t out_index = UINT32_MAX, uint32_t in_index = UINT32_MAX)
        : OutputTask(out_task),
          OutputIndex(out_index),
          InputIndex(in_index)
    {
    }

    // Does deep-copy of TaskInput, used because String's reference count is not thread-safe
    TaskInput Clone() const { return TaskInput(OutputTask.Clone(), OutputIndex, InputIndex); }
};

// Makes a deep copy of a vector of strings (copy the vector, and explicitly copy each string)
std::vector<String> Clone(const std::vector<String> &v);
// Makes a deep copy of a vector of string pairs (copy the vector, and explicitly copy each string)
std::vector<std::pair<String, String>> Clone(const std::vector<std::pair<String, String>> &v);
// Makes a deep copy of a vector of TaskInput (copy the vector, and deep copy TaskInput, copying each of its fields)
std::vector<TaskInput> Clone(const std::vector<TaskInput> &v);

class Task
{
public:
    Task(const String &name, ITaskManager *task_manager);
    Task(const String &name, ITaskManager *task_manager, const std::vector<TaskInput> &input_tasks);
    virtual ~Task() {}

    const String &GetName() const { return _name; }
    TaskState GetState() const;
    const std::vector<TaskInput> &GetInputs() const { return _inputs; }
    HError GetResult() const;
    std::vector<String> GetOutputData() const;
    String GetLogBuffer() const;
    // The program this task runs for diagnostics, "agsbuild" if it runs none
    virtual std::string GetTool() const { return "agsbuild"; }

    void Cancel();
    // Stops a running task as soon as possible, and makes it end as Cancelled. Safe to call from
    // another thread, also before the task has started.
    void Abort();
    bool IsAborted() const;
    void SetInputData(uint32_t in_index, const String &data);
    // Makes the task succeed without doing its work when the condition, asked as the task starts
    // (after the tasks it depends on), is true: for the work of an earlier build that is up to date
    void SetSkipCondition(std::function<bool()> skip) { _skip = std::move(skip); }

    HError Run();

protected:
    virtual HError RunImpl() { return HError::None(); }
    // Called by Abort; has to stop RunImpl by some means
    virtual void OnAbort() {}

    const String _name;
    ITaskManager *const _mgr = nullptr;
    TaskState _state = TaskState::Pending;
    bool _aborted = false;
    HError _result = HError::None();
    const std::vector<TaskInput> _inputs;
    std::function<bool()> _skip;
    std::vector<String> _inputData;
    std::vector<String> _outputData;
    std::unique_ptr<AGS::Common::TextStreamWriter> _logWriter;
    mutable std::vector<uint8_t> _logBuffer;
    mutable std::mutex _mutex;
};

class TaskStub : public Task
{
public:
    TaskStub(const String &name, ITaskManager *task_manager) : Task(name, task_manager) {}
    TaskStub(const String &name, ITaskManager *task_manager, const std::vector<TaskInput> &input_tasks)
        : Task(name, task_manager, input_tasks)
    {
    }
};

enum class FileMoveOp
{
    Move,
    Copy,
    Hardlink
};

class TaskMoveFiles : public Task
{
public:
    TaskMoveFiles(const String &name, ITaskManager *task_manager, const std::vector<std::pair<String, String>> &files,
                  FileMoveOp file_op, bool skip_if_no_src)
        : Task(name, task_manager),
          _files(Clone(files)),
          _fileOp(file_op),
          _skipIfNoSrc(skip_if_no_src)
    {
    }
    TaskMoveFiles(const String &name, ITaskManager *task_manager, const std::vector<std::pair<String, String>> &files,
                  FileMoveOp file_op, bool skip_if_no_src, const std::vector<TaskInput> &input_tasks)
        : Task(name, task_manager, input_tasks),
          _files(Clone(files)),
          _fileOp(file_op),
          _skipIfNoSrc(skip_if_no_src)
    {
    }

private:
    HError RunImpl() override;

    std::vector<std::pair<String, String>> _files;
    FileMoveOp _fileOp = FileMoveOp::Move;
    bool _skipIfNoSrc = false;
};

class TaskDeleteFiles : public Task
{
public:
    TaskDeleteFiles(const String &name, ITaskManager *task_manager, const std::vector<String> &files)
        : Task(name, task_manager),
          _files(Clone(files))
    {
    }
    TaskDeleteFiles(const String &name, ITaskManager *task_manager, const std::vector<String> &files,
                    const std::vector<TaskInput> &input_tasks)
        : Task(name, task_manager, input_tasks),
          _files(Clone(files))
    {
    }

private:
    HError RunImpl() override;

    std::vector<String> _files;
};

class TaskWriteStringList : public Task
{
public:
    TaskWriteStringList(const String &name, ITaskManager *task_manager, const String &filepath,
                        std::vector<String> &list)
        : Task(name, task_manager),
          _filepath(filepath.Clone()),
          _list(Clone(list))
    {
    }
    TaskWriteStringList(const String &name, ITaskManager *task_manager, const String &filepath,
                        std::vector<String> &list, const std::vector<TaskInput> &input_tasks)
        : Task(name, task_manager, input_tasks),
          _filepath(filepath.Clone()),
          _list(Clone(list))
    {
    }

private:
    HError RunImpl() override;

    String _filepath;
    std::vector<String> _list;
};

struct PipedProcessParams
{
    String ExePath; // the program's path or name, as it is
    String Params;  // the text of the command line after the program
    bool OutputToStdOut = false;

    PipedProcessParams() = default;
    PipedProcessParams(const String &exe_path, const String &params, bool out_to_std = false)
        : ExePath(exe_path),
          Params(params),
          OutputToStdOut(out_to_std)
    {
    }
    // The command line made of separate arguments, each quoted as it needs
    PipedProcessParams(const String &exe_path, const ProcessArgs &args, bool out_to_std = false);

    // Does deep-copy of PipedProcessParams, used because String's reference count is not thread-safe
    PipedProcessParams Clone() const { return PipedProcessParams(ExePath.Clone(), Params.Clone(), OutputToStdOut); }
};

class TaskPipedProcess : public Task
{
public:
    TaskPipedProcess(const String &name, ITaskManager *task_manager, const PipedProcessParams &params);
    TaskPipedProcess(const String &name, ITaskManager *task_manager, const PipedProcessParams &params,
                     const std::vector<TaskInput> &input_tasks);

    std::string GetTool() const override;

protected:
    // Runs the program, its output going to the log; output_start, if given, gets the length of
    // the log where that output begins
    HError RunProcess(size_t *output_start);

private:
    HError RunImpl() override { return RunProcess(nullptr); }
    void OnAbort() override;

    const PipedProcessParams _params;
    std::mutex _processMutex;
    PipedProcess *_process = nullptr; // the running process, if any
};

class TaskManager : public ITaskManager
{
public:
    TaskManager(uint32_t max_threads, bool verbose = false);

    void AddTask(std::unique_ptr<Task> &&task) override;
    HError RunAll();

private:
    void RunReadyTasks();
    // Runs the task on a thread of its own, then wakes RunAll
    void RunTaskOnThread(Task *task);
    bool UpdateTaskState(bool &has_any_task_succeed);
    void CancelTask(Task *task, const String &parent_task, std::vector<String> &cancel_tasks);
    void CancelTaskDependents(const String &task_name, std::vector<String> &cancel_tasks);
    // Cancels the whole build: nothing waiting starts, running tasks are stopped
    void CancelEverything();
    void ReportFinishedTask(Task *task, TaskState state);
    void MoveTasks(std::vector<String> &tasks, std::unordered_map<String, Task *> &from,
                   std::unordered_map<String, Task *> &to);

    struct ThreadData
    {
        uint32_t Slot = 0u;
        AGSBuild::Task *Task = nullptr;
        std::thread Thread;

        ThreadData(uint32_t slot) : Slot(slot) {}
    };

    // Main tasks collection, used for lifetime control and general lookup
    std::unordered_map<String, std::unique_ptr<Task>> _allTasks;
    // Lookup collection of tasks awaiting to be run
    std::unordered_map<String, Task *> _pendingTasks;
    // Lookup collection of the currently running tasks
    std::unordered_map<String, Task *> _runTasks;
    // Lookup collection of the finished tasks (successful, failed or cancelled)
    std::unordered_map<String, Task *> _doneTasks;
    std::vector<ThreadData> _threads;
    uint32_t _freeThreads = 0u;
    uint32_t _unnamedTaskCounter = 0u;
    bool _cancelHandled = false;
    bool _verbose = false;
    std::mutex _mutex;
    // Set by a task's thread when the task has finished, for RunAll, which waits on _wake
    bool _taskFinished = false;
    std::condition_variable _wake;
    std::mutex _wakeMutex;
};

// How a diagnostic in the output of a finished task is reported. The exit code tells whether a
// task failed, so the errors of a task that succeeded are warnings: a build that succeeds has no
// errors (spriteimport printed errors for the sprites it could not import, and went on).
Diag::Severity SeverityForTaskState(Diag::Severity level, TaskState state);

HError WriteStringListToTextFile(const String &filename, const std::vector<String> &list);

} // namespace AGSBuild
