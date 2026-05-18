#define _CRT_SECURE_NO_WARNINGS
#include <iostream>
#include <windows.h>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

using namespace std;

HANDLE hConsoleMutex = NULL;
CRITICAL_SECTION csLocalSync;

void SafePrint(const string& text, DWORD pid) {
    EnterCriticalSection(&csLocalSync);

    if (hConsoleMutex) WaitForSingleObject(hConsoleMutex, INFINITE);
    cout << "PROC." << hex << uppercase << pid << dec << nouppercase << ": " << text << endl;
    if (hConsoleMutex) ReleaseMutex(hConsoleMutex);

    LeaveCriticalSection(&csLocalSync);
}

PROCESS_INFORMATION SpawnChildProcess(const string& exeName, const string& arguments) {
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    string cmdLine = exeName + " " + arguments;

    CreateProcessA(NULL, &cmdLine[0], NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    return pi;
}

int RunMutexChild(HANDLE hInheritedMutex, DWORD pid) {
    SafePrint("Inherited mutex received. Waiting to lock...", pid);
    WaitForSingleObject(hInheritedMutex, INFINITE);
    SafePrint("Works with inherited mutex (1.5 sec)...", pid);
    Sleep(1500);
    ReleaseMutex(hInheritedMutex);
    CloseHandle(hInheritedMutex);
    return 0;
}

int RunWorker(int id, HANDLE hEvent, HANDLE hSemaphore, DWORD pid) {
    WaitForSingleObject(hEvent, INFINITE);

    WaitForSingleObject(hSemaphore, INFINITE);

    srand((unsigned int)(pid + time(NULL) + id));
    int workTime = 1000 + rand() % 2000;

    SafePrint(">>> Worker #" + to_string(id) + " ENTERED semaphore (working " + to_string(workTime) + " ms)", pid);
    Sleep(workTime);
    SafePrint("<<< Worker #" + to_string(id) + " EXITED semaphore.", pid);

    ReleaseSemaphore(hSemaphore, 1, NULL);

    CloseHandle(hEvent);
    CloseHandle(hSemaphore);
    return 0;
}

int main(int argc, char* argv[]) {
    InitializeCriticalSection(&csLocalSync);

    hConsoleMutex = CreateMutexA(NULL, FALSE, "sp_lab1_print_mutex");
    DWORD pid = GetCurrentProcessId();

    if (argc > 1) {
        string mode = argv[1];
        if (mode == "MUTEX_CHILD") {
            HANDLE hMutex = (HANDLE)stoull(argv[2]);
            return RunMutexChild(hMutex, pid);
        }
        else if (mode == "WORKER") {
            int id = stoi(argv[2]);
            HANDLE hEvent = (HANDLE)stoull(argv[3]);
            HANDLE hSemaphore = (HANDLE)stoull(argv[4]);
            return RunWorker(id, hEvent, hSemaphore, pid);
        }
    }

    HANDLE hSingleMutex = CreateMutexA(NULL, FALSE, "sp_lab_1_singlerun");
    if (!hSingleMutex || (GetLastError() == ERROR_ALREADY_EXISTS)) {
        cout << "Process (" << hex << uppercase << pid << dec << "): ONLY a single copy allowed to run!\n";
        return 0;
    }

    SafePrint("=== Main process started ===", pid);

	//anonymous mutex (inheritance)

    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };

    HANDLE hAnonymousMutex = CreateMutexA(&sa, FALSE, NULL);
    SafePrint("Anonymous mutex created. Starting inheriting process...", pid);

    PROCESS_INFORMATION piMutex = SpawnChildProcess(argv[0], "MUTEX_CHILD " + to_string((unsigned long long)hAnonymousMutex));
    WaitForSingleObject(piMutex.hProcess, INFINITE);
    CloseHandle(piMutex.hProcess);
    CloseHandle(piMutex.hThread);

    //10 workers

    HANDLE hStartEvent = CreateEventA(&sa, 1, FALSE, NULL);
    HANDLE hSemaphore = CreateSemaphoreA(&sa, 3, 3, NULL);
    vector<HANDLE> hWorkers;

    SafePrint("Starting 10 worker processes...", pid);
    for (int i = 0; i < 10; ++i) {
        string args = "WORKER " + to_string(i + 1) + " " +
            to_string((unsigned long long)hStartEvent) + " " +
            to_string((unsigned long long)hSemaphore);

        PROCESS_INFORMATION piW = SpawnChildProcess(argv[0], args);
        hWorkers.push_back(piW.hProcess);
        CloseHandle(piW.hThread);
    }

    SafePrint("Signaling event to let workers start simultaneously...", pid);
    SetEvent(hStartEvent);

    HANDLE hTimer = CreateWaitableTimerA(NULL, FALSE, NULL);
    LARGE_INTEGER dueTime;
    dueTime.QuadPart = -(LONGLONG)5000 * 10000;

    SetWaitableTimer(hTimer, &dueTime, 0, NULL, NULL, FALSE);
    SafePrint("Main process waiting for timer (5 sec)...", pid);
    WaitForSingleObject(hTimer, INFINITE);

    SafePrint("\n=== Timer finished ticking ===", pid);

    SafePrint("--- Snapshot of Workers Status ---", pid);
    for (int i = 0; i < 10; ++i) {
        if (WaitForSingleObject(hWorkers[i], 0) == WAIT_OBJECT_0) {
            SafePrint("Worker #" + to_string(i + 1) + ": FINISHED", pid);
        }
        else {
            SafePrint("Worker #" + to_string(i + 1) + ": WORKING/WAITING", pid);
        }
    }
    SafePrint("\n", pid);

    DWORD waitResult = WaitForMultipleObjects(10, hWorkers.data(), TRUE, 0);
    if (waitResult != WAIT_OBJECT_0) {
        SafePrint("WARNING: Some workers are still running. Main process will wait...", pid);
        WaitForMultipleObjects(10, hWorkers.data(), TRUE, INFINITE);
    }
    SafePrint("All 10 worker processes are now officially finished.", pid);

    for (HANDLE h : hWorkers) CloseHandle(h);
    CloseHandle(hStartEvent);
    CloseHandle(hSemaphore);
    CloseHandle(hTimer);
    CloseHandle(hAnonymousMutex);
    CloseHandle(hSingleMutex);
    if (hConsoleMutex) CloseHandle(hConsoleMutex);
    DeleteCriticalSection(&csLocalSync);

    SafePrint("=== Laboratory Work Completed ===", pid);
    system("pause");
    return 0;
}