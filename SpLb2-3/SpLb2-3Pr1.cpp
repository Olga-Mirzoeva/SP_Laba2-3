#include <windows.h>
#include <process.h>
#include <tchar.h>
#include "Resource.h"

// ----------------------
// Идентификаторы команд для меню
// ----------------------
// Для "Поток 1"
#define ID_THREAD1_CREATE            101
#define ID_THREAD1_CREATE_SUSPENDED  102
#define ID_THREAD1_SUSPEND           103
#define ID_THREAD1_RESUME            104
#define ID_THREAD1_DESTROY           105
#define ID_THREAD1_PRIORITY_UP       106
#define ID_THREAD1_PRIORITY_DOWN     107
#define IDC_LIST_THREAD_INFO         1100
#define IDD_THREAD_INFO              1010

// Для "Поток 2"
#define ID_THREAD2_CREATE            201
#define ID_THREAD2_CREATE_SUSPENDED  202
#define ID_THREAD2_SUSPEND           203
#define ID_THREAD2_RESUME            204
#define ID_THREAD2_DESTROY           205
#define ID_THREAD2_PRIORITY_UP       206
#define ID_THREAD2_PRIORITY_DOWN     207

// Для "Информация о потоках"
#define ID_INFO_PRIMARY              301
#define ID_INFO_THREAD1              302
#define ID_INFO_THREAD2              303

// Для анимации
#define ID_ANIMATION_START           1000

// Для "Синхронизация"
#define ID_SYNC_ENABLE               4000
#define ID_SYNC_DISABLE              4001

// ----------------------
// Глобальные переменные
// ----------------------
HWND g_hWnd;                   // Главное окно
HMENU g_hMenu;                 // Главное меню

// Массив дескрипторов потоков: индекс 0 – первичный (главный), 1 – "Поток 1", 2 – "Поток 2"
HANDLE hSecThread[3] = { NULL, NULL, NULL };
DWORD dwSecThreadId[3];        // Идентификаторы вторичных потоков
UINT g_uThCount = 0;           // Количество созданных вторичных потоков

// Время создания потоков: 0 – первичный, 1 и 2 – вторичные
DWORD g_dwThreadCreationTime[3] = { 0, 0, 0 };
// Флаги, показывающие, что вторичный поток приостановлен
bool g_bThreadSuspended[3] = { false, false, false };

HANDLE hAnimThread = NULL;     // Поток анимации
DWORD dwAnimThreadId;          // Его идентификатор

// Глобальная переменная для синхронизации (если true, используется мьютекс)
// Объявлена как volatile, чтобы изменения были сразу видны всем потокам.
volatile bool g_bSyncEnabled = false;
// Глобальный объект мьютекса для синхронизации доступа к выводу в окно
HANDLE g_hMutex = NULL;

// Структура для передачи параметров вторичному потоку
struct ThreadParams {
    int threadNum;      // 1 для "Поток 1", 2 для "Поток 2"
    POINT startPoint;   // Начальная позиция вывода текста
};

// Прототипы функций
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
DWORD WINAPI SecondaryThreadFunction(LPVOID lpParam);
DWORD WINAPI AnimationThreadFunction(LPVOID lpParam);

void CreateThreadFunction(int threadNum);
void CreateSuspendedThreadFunction(int threadNum);
void SuspendThreadFunction(int threadNum);
void ResumeThreadFunction(int threadNum);
void DestroyThreadFunction(int threadNum);
void IncreasePriorityFunction(int threadNum);
void DecreasePriorityFunction(int threadNum);

void CreateAnimationThread();
void SuspendAnimationThread();
void ResumeAnimationThread();
void DestroyAnimationThread();

// Диалоговая процедура для отображения информации о потоке
// (ресурс: IDD_THREAD_INFO, элемент списка: IDC_LIST_THREAD_INFO)
INT_PTR CALLBACK ThreadInfoDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    static int threadIndex; // 0 - первичный, 1 - Поток 1, 2 - Поток 2
    switch (message)
    {
    case WM_INITDIALOG:
    {
        threadIndex = (int)lParam; // передаётся через DialogBoxParam
        HWND hList = GetDlgItem(hDlg, IDC_LIST_THREAD_INFO);
        if (hList)
        {
            TCHAR buffer[256];
            DWORD threadId;
            HANDLE hThread;
            int priority;
            const TCHAR* stateStr = TEXT("Не создан");
            DWORD creationTime = 0;
            DWORD elapsed = 0;

            if (threadIndex == 0) { // первичный поток
                threadId = GetCurrentThreadId();
                hThread = GetCurrentThread();
                DWORD exitCode;
                if (GetExitCodeThread(GetCurrentThread(), &exitCode)) {
                    if (exitCode == STILL_ACTIVE)
                        stateStr = TEXT("Активное");
                    else {
                        wsprintf(buffer, TEXT("Завершено (код %lu)"), exitCode);
                        stateStr = buffer;
                    }
                }
                priority = GetThreadPriority(GetCurrentThread());
                creationTime = g_dwThreadCreationTime[0];
            }
            else { // вторичный поток
                if (hSecThread[threadIndex] != NULL) {
                    threadId = dwSecThreadId[threadIndex];
                    hThread = hSecThread[threadIndex];
                    DWORD exitCode;
                    if (GetExitCodeThread(hSecThread[threadIndex], &exitCode)) {
                        if (exitCode == STILL_ACTIVE)
                            stateStr = g_bThreadSuspended[threadIndex] ? TEXT("Ожидание") : TEXT("Активное");
                        else {
                            wsprintf(buffer, TEXT("Завершено (код %lu)"), exitCode);
                            stateStr = buffer;
                        }
                    }
                    priority = GetThreadPriority(hSecThread[threadIndex]);
                    creationTime = g_dwThreadCreationTime[threadIndex];
                }
                else {
                    threadId = 0;
                    hThread = NULL;
                    priority = 0;
                    stateStr = TEXT("Не создан");
                    creationTime = 0;
                }
            }
            elapsed = (GetTickCount() - creationTime) / 1000;
            wsprintf(buffer, TEXT("Идентификатор потока: %lu"), threadId);
            SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)buffer);
            wsprintf(buffer, TEXT("Дескриптор потока: 0x%p"), hThread);
            SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)buffer);
            wsprintf(buffer, TEXT("Состояние потока: %s"), stateStr);
            SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)buffer);
            wsprintf(buffer, TEXT("Относительный приоритет: %d"), priority);
            SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)buffer);
            wsprintf(buffer, TEXT("Время работы потока: %lu сек"), elapsed);
            SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)buffer);
        }
    }
    return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// ----------------------
// Функции управления вторичными потоками
// ----------------------
void CreateThreadFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        MessageBox(NULL, TEXT("Поток уже создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        return;
    }
    ThreadParams* params = new ThreadParams();
    params->threadNum = threadNum;
    if (threadNum == 1) {
        params->startPoint.x = 50;
        params->startPoint.y = 50;
    }
    else if (threadNum == 2) {
        params->startPoint.x = 50;
        params->startPoint.y = 100;
    }
    hSecThread[threadNum] = CreateThread(NULL, 0, SecondaryThreadFunction, params, 0, &dwSecThreadId[threadNum]);
    if (hSecThread[threadNum] != NULL) {
        TCHAR msg[100];
        _stprintf_s(msg, TEXT("Создан поток %d"), threadNum);
        MessageBox(NULL, msg, TEXT("Создание потока"), MB_OK | MB_ICONINFORMATION);
        g_uThCount++;
        g_dwThreadCreationTime[threadNum] = GetTickCount();
        g_bThreadSuspended[threadNum] = false;
    }
    else {
        MessageBox(NULL, TEXT("Не удалось создать поток!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        delete params;
    }
}

void CreateSuspendedThreadFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        MessageBox(NULL, TEXT("Поток уже создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        return;
    }
    ThreadParams* params = new ThreadParams();
    params->threadNum = threadNum;
    if (threadNum == 1) {
        params->startPoint.x = 50;
        params->startPoint.y = 50;
    }
    else if (threadNum == 2) {
        params->startPoint.x = 50;
        params->startPoint.y = 100;
    }
    hSecThread[threadNum] = CreateThread(NULL, 0, SecondaryThreadFunction, params, CREATE_SUSPENDED, &dwSecThreadId[threadNum]);
    if (hSecThread[threadNum] != NULL) {
        TCHAR msg[100];
        _stprintf_s(msg, TEXT("Создан ждущий поток %d"), threadNum);
        MessageBox(NULL, msg, TEXT("Создание ждущего потока"), MB_OK | MB_ICONINFORMATION);
        g_uThCount++;
        g_dwThreadCreationTime[threadNum] = GetTickCount();
        g_bThreadSuspended[threadNum] = true;
    }
    else {
        MessageBox(NULL, TEXT("Не удалось создать ждущий поток!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        delete params;
    }
}

void SuspendThreadFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        SuspendThread(hSecThread[threadNum]);
        g_bThreadSuspended[threadNum] = true;
        TCHAR msg[100];
        _stprintf_s(msg, TEXT("Поток %d приостановлен"), threadNum);
        MessageBox(NULL, msg, TEXT("Приостановка потока"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Поток не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void ResumeThreadFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        ResumeThread(hSecThread[threadNum]);
        g_bThreadSuspended[threadNum] = false;
        TCHAR msg[100];
        _stprintf_s(msg, TEXT("Поток %d возобновлён"), threadNum);
        MessageBox(NULL, msg, TEXT("Возобновление потока"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Поток не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void DestroyThreadFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        TerminateThread(hSecThread[threadNum], 0);
        CloseHandle(hSecThread[threadNum]);
        hSecThread[threadNum] = NULL;
        TCHAR msg[100];
        _stprintf_s(msg, TEXT("Поток %d уничтожен"), threadNum);
        MessageBox(NULL, msg, TEXT("Уничтожение потока"), MB_OK | MB_ICONINFORMATION);
        g_uThCount--;
    }
    else {
        MessageBox(NULL, TEXT("Поток не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void IncreasePriorityFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        int prio = GetThreadPriority(hSecThread[threadNum]);
        if (prio < THREAD_PRIORITY_HIGHEST) {
            SetThreadPriority(hSecThread[threadNum], prio + 1);
            TCHAR msg[100];
            _stprintf_s(msg, TEXT("Приоритет потока %d увеличен"), threadNum);
            MessageBox(NULL, msg, TEXT("Изменение приоритета"), MB_OK | MB_ICONINFORMATION);
        }
    }
    else {
        MessageBox(NULL, TEXT("Поток не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void DecreasePriorityFunction(int threadNum) {
    if (hSecThread[threadNum] != NULL) {
        int prio = GetThreadPriority(hSecThread[threadNum]);
        if (prio > THREAD_PRIORITY_LOWEST) {
            SetThreadPriority(hSecThread[threadNum], prio - 1);
            TCHAR msg[100];
            _stprintf_s(msg, TEXT("Приоритет потока %d уменьшён"), threadNum);
            MessageBox(NULL, msg, TEXT("Изменение приоритета"), MB_OK | MB_ICONINFORMATION);
        }
    }
    else {
        MessageBox(NULL, TEXT("Поток не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

// Функция вторичного потока, реализующая атомарное выполнение N шагов вывода,
// где N = 2. Под однократным выводом строки понимается последовательный вывод всех символов
// строки со сдвигом от левого края окна. После завершения вывода строка начинается заново.
DWORD WINAPI SecondaryThreadFunction(LPVOID lpParam) {
    ThreadParams* params = (ThreadParams*)lpParam;
    int threadNum = params->threadNum;
    POINT startPoint = params->startPoint;
    delete params;

    TCHAR baseMsg[128];
    _stprintf_s(baseMsg, TEXT("Вторичный поток создала Мирзоева"));

    // N = 2: атомарный блок состоит из двух полных проходов вывода строки
    const int atomicPasses = 2;
    int globalStepCount = 0;

    while (true) {
        if (g_bSyncEnabled) {
            // Ждем мьютекс, чтобы получить исключительное право на атомарный вывод
            WaitForSingleObject(g_hMutex, INFINITE);
            for (int p = 0; p < atomicPasses; p++) {
                // Для каждого прохода начинаем с левого края
                startPoint.x = 0;
                // Получаем размеры текста
                HDC hdc = GetDC(g_hWnd);
                SIZE textSize;
                GetTextExtentPoint32(hdc, baseMsg, _tcslen(baseMsg), &textSize);
                ReleaseDC(g_hWnd, hdc);
                // Выполняем вывод сдвигая строку на 1 пиксель за шаг
                for (int i = 0; i < textSize.cx; i++) {
                    HDC hdc = GetDC(g_hWnd);
                    RECT rc;
                    GetClientRect(g_hWnd, &rc);
                    // Очищаем область вывода (30 пикселей по высоте)
                    RECT textRect = { 0, startPoint.y, rc.right, startPoint.y + 30 };
                    FillRect(hdc, &textRect, (HBRUSH)(COLOR_WINDOW + 1));
                    TCHAR outMsg[256];
                    _stprintf_s(outMsg, TEXT("%s [Шаг %d]"), baseMsg, globalStepCount + 1);
                    TextOut(hdc, startPoint.x, startPoint.y, outMsg, _tcslen(outMsg));
                    ReleaseDC(g_hWnd, hdc);

                    startPoint.x += 1;
                    globalStepCount++;
                    Sleep(100);
                }
            }
            ReleaseMutex(g_hMutex);
        }
        else {
            // Без синхронизации: просто выводим строку с сдвигом на 20 пикселей
            HDC hdc = GetDC(g_hWnd);
            RECT rc;
            GetClientRect(g_hWnd, &rc);
            RECT textRect = { 0, startPoint.y, rc.right, startPoint.y + 30 };
            FillRect(hdc, &textRect, (HBRUSH)(COLOR_WINDOW + 1));
            TCHAR outMsg[256];
            _stprintf_s(outMsg, TEXT("%s [Шаг %d]"), baseMsg, globalStepCount + 1);
            TextOut(hdc, startPoint.x, startPoint.y, outMsg, _tcslen(outMsg));
            SIZE textSize;
            GetTextExtentPoint32(hdc, outMsg, _tcslen(outMsg), &textSize);
            ReleaseDC(g_hWnd, hdc);
            startPoint.x += 20;
            if (startPoint.x > rc.right)
                startPoint.x = -textSize.cx;
            globalStepCount++;
            Sleep(1000);
        }
    }
    return 0;
}

// Обертки для "Поток 1" (индекс 1)
void CreatePrimaryThread() { CreateThreadFunction(1); }
void CreateSuspendedPrimaryThread() { CreateSuspendedThreadFunction(1); }
void SuspendPrimaryThread() { SuspendThreadFunction(1); }
void ResumePrimaryThread() { ResumeThreadFunction(1); }
void DestroyPrimaryThread() { DestroyThreadFunction(1); }
void IncreasePriorityPrimaryThread() { IncreasePriorityFunction(1); }
void DecreasePriorityPrimaryThread() { DecreasePriorityFunction(1); }

// Обертки для "Поток 2" (индекс 2)
void CreateSecondaryThread() { CreateThreadFunction(2); }
void CreateSuspendedSecondaryThread() { CreateSuspendedThreadFunction(2); }
void SuspendSecondaryThread() { SuspendThreadFunction(2); }
void ResumeSecondaryThread() { ResumeThreadFunction(2); }
void DestroySecondaryThread() { DestroyThreadFunction(2); }
void IncreasePrioritySecondaryThread() { IncreasePriorityFunction(2); }
void DecreasePrioritySecondaryThread() { DecreasePriorityFunction(2); }

// ----------------------
// Функции для потока анимации
// ----------------------
void CreateAnimationThread() {
    if (hAnimThread != NULL) {
        MessageBox(NULL, TEXT("Поток анимации уже создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        return;
    }
    hAnimThread = CreateThread(NULL, 0, AnimationThreadFunction, NULL, 0, &dwAnimThreadId);
    if (hAnimThread != NULL) {
        MessageBox(NULL, TEXT("Создан поток анимации"), TEXT("Анимация"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Не удалось создать поток анимации!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void SuspendAnimationThread() {
    if (hAnimThread != NULL) {
        SuspendThread(hAnimThread);
        MessageBox(NULL, TEXT("Поток анимации приостановлен"), TEXT("Анимация"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Поток анимации не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void ResumeAnimationThread() {
    if (hAnimThread != NULL) {
        ResumeThread(hAnimThread);
        MessageBox(NULL, TEXT("Поток анимации возобновлён"), TEXT("Анимация"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Поток анимации не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

void DestroyAnimationThread() {
    if (hAnimThread != NULL) {
        TerminateThread(hAnimThread, 0);
        CloseHandle(hAnimThread);
        hAnimThread = NULL;
        MessageBox(NULL, TEXT("Поток анимации уничтожен"), TEXT("Анимация"), MB_OK | MB_ICONINFORMATION);
    }
    else {
        MessageBox(NULL, TEXT("Поток анимации не создан!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
    }
}

// Функция потока анимации: рисует движущийся эллипс
DWORD WINAPI AnimationThreadFunction(LPVOID lpParam) {
    HDC hdc = GetDC(g_hWnd);
    int x = 0;
    while (true) {
        RECT rc;
        GetClientRect(g_hWnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
        Ellipse(hdc, x, 250, x + 100, 350);
        x += 10;
        if (x > rc.right) x = -100;
        Sleep(50);
    }
    ReleaseDC(g_hWnd, hdc);
    return 0;
}

// ----------------------
// Основная функция программы
// ----------------------
int APIENTRY _tWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPTSTR lpCmdLine, int nCmdShow) {
    // Создаем неименованный мьютекс
    g_hMutex = CreateMutex(NULL, FALSE, NULL);
    if (g_hMutex == NULL) {
        MessageBox(NULL, TEXT("Не удалось создать мьютекс!"), TEXT("Ошибка"), MB_OK | MB_ICONERROR);
        return 1;
    }

    WNDCLASSEX wcex = { sizeof(WNDCLASSEX) };
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIcon(hInstance, IDI_APPLICATION);
    wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszClassName = TEXT("MyClass");
    wcex.hIconSm = LoadIcon(wcex.hInstance, IDI_APPLICATION);
    RegisterClassEx(&wcex);

    g_hWnd = CreateWindow(TEXT("MyClass"), TEXT("Многопоточное приложение"), WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, hInstance, NULL);
    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    g_dwThreadCreationTime[0] = GetTickCount();

    HMENU hMenuMain = CreateMenu();

    // PopUp меню "Поток 1"
    HMENU hSubMenuThread1 = CreatePopupMenu();
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_CREATE, TEXT("Создать поток"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_CREATE_SUSPENDED, TEXT("Создать ждущий поток"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_SUSPEND, TEXT("Приостановить поток"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_RESUME, TEXT("Продолжить работу потока"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_DESTROY, TEXT("Уничтожить поток"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_PRIORITY_UP, TEXT("Увеличить приоритет"));
    AppendMenu(hSubMenuThread1, MF_STRING, ID_THREAD1_PRIORITY_DOWN, TEXT("Уменьшить приоритет"));
    AppendMenu(hMenuMain, MF_POPUP, (UINT_PTR)hSubMenuThread1, TEXT("Поток 1"));

    // PopUp меню "Поток 2"
    HMENU hSubMenuThread2 = CreatePopupMenu();
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_CREATE, TEXT("Создать поток"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_CREATE_SUSPENDED, TEXT("Создать ждущий поток"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_SUSPEND, TEXT("Приостановить поток"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_RESUME, TEXT("Продолжить работу потока"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_DESTROY, TEXT("Уничтожить поток"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_PRIORITY_UP, TEXT("Увеличить приоритет"));
    AppendMenu(hSubMenuThread2, MF_STRING, ID_THREAD2_PRIORITY_DOWN, TEXT("Уменьшить приоритет"));
    AppendMenu(hMenuMain, MF_POPUP, (UINT_PTR)hSubMenuThread2, TEXT("Поток 2"));

    // PopUp меню "Информация о потоках"
    HMENU hSubMenuInfo = CreatePopupMenu();
    AppendMenu(hSubMenuInfo, MF_STRING, ID_INFO_PRIMARY, TEXT("Первичный поток"));
    AppendMenu(hSubMenuInfo, MF_STRING, ID_INFO_THREAD1, TEXT("Поток 1"));
    AppendMenu(hSubMenuInfo, MF_STRING, ID_INFO_THREAD2, TEXT("Поток 2"));
    AppendMenu(hMenuMain, MF_POPUP, (UINT_PTR)hSubMenuInfo, TEXT("Информация о потоках"));

    // PopUp меню "Синхронизация" с вкладками "Синхронизация включить" и "Синхронизация выключить"
    HMENU hSubMenuSync = CreatePopupMenu();
    AppendMenu(hSubMenuSync, MF_STRING, ID_SYNC_ENABLE, TEXT("Синхронизация включить"));
    AppendMenu(hSubMenuSync, MF_STRING, ID_SYNC_DISABLE, TEXT("Синхронизация выключить"));
    AppendMenu(hMenuMain, MF_POPUP, (UINT_PTR)hSubMenuSync, TEXT("Синхронизация"));

    // Пункт для запуска анимации
    AppendMenu(hMenuMain, MF_STRING, ID_ANIMATION_START, TEXT("Анимация"));

    SetMenu(g_hWnd, hMenuMain);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // Закрываем мьютекс
    CloseHandle(g_hMutex);

    return (int)msg.wParam;
}

// ----------------------
// Оконная процедура
// ----------------------
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
            // Команды для "Поток 1"
        case ID_THREAD1_CREATE:            CreateThreadFunction(1); break;
        case ID_THREAD1_CREATE_SUSPENDED:  CreateSuspendedThreadFunction(1); break;
        case ID_THREAD1_SUSPEND:           SuspendThreadFunction(1); break;
        case ID_THREAD1_RESUME:            ResumeThreadFunction(1); break;
        case ID_THREAD1_DESTROY:           DestroyThreadFunction(1); break;
        case ID_THREAD1_PRIORITY_UP:       IncreasePriorityFunction(1); break;
        case ID_THREAD1_PRIORITY_DOWN:     DecreasePriorityFunction(1); break;
            // Команды для "Поток 2"
        case ID_THREAD2_CREATE:            CreateSecondaryThread(); break;
        case ID_THREAD2_CREATE_SUSPENDED:  CreateSuspendedThreadFunction(2); break;
        case ID_THREAD2_SUSPEND:           SuspendThreadFunction(2); break;
        case ID_THREAD2_RESUME:            ResumeThreadFunction(2); break;
        case ID_THREAD2_DESTROY:           DestroyThreadFunction(2); break;
        case ID_THREAD2_PRIORITY_UP:       IncreasePriorityFunction(2); break;
        case ID_THREAD2_PRIORITY_DOWN:     DecreasePriorityFunction(2); break;
            // Команды меню "Информация о потоках"
        case ID_INFO_PRIMARY:
            DialogBoxParam(GetModuleHandle(NULL), MAKEINTRESOURCE(IDD_THREAD_INFO),
                hWnd, ThreadInfoDlgProc, (LPARAM)0);
            break;
        case ID_INFO_THREAD1:
            DialogBoxParam(GetModuleHandle(NULL), MAKEINTRESOURCE(IDD_THREAD_INFO),
                hWnd, ThreadInfoDlgProc, (LPARAM)1);
            break;
        case ID_INFO_THREAD2:
            DialogBoxParam(GetModuleHandle(NULL), MAKEINTRESOURCE(IDD_THREAD_INFO),
                hWnd, ThreadInfoDlgProc, (LPARAM)2);
            break;
            // Команды меню "Синхронизация"
        case ID_SYNC_ENABLE:
            g_bSyncEnabled = true;
            MessageBox(NULL, TEXT("Синхронизация включена"), TEXT("Синхронизация"), MB_OK | MB_ICONINFORMATION);
            break;
        case ID_SYNC_DISABLE:
            g_bSyncEnabled = false;
            MessageBox(NULL, TEXT("Синхронизация выключена"), TEXT("Синхронизация"), MB_OK | MB_ICONINFORMATION);
            break;
            // Команда запуска анимации
        case ID_ANIMATION_START:
            CreateAnimationThread();
            break;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}