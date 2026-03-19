/********************************************************************************************
Custom Shell Implementation

This program implements a simple shell that supports:
1. Single command execution
2. Multiple commands in parallel (&&)
3. Multiple commands in sequence (##)
4. Output redirection (>)

*********************************************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>   // exit()
#include <unistd.h>   // fork(), getpid(), exec()
#include <sys/wait.h> // wait()
#include <signal.h>   // signal()
#include <fcntl.h>    // open(), close()

// ================= GLOBAL VARIABLES ===================
char **parsedTasks; // Stores commands parsed from input
int taskCounter;    // Number of parsed commands
char *rawInput;     // User’s input line
char *redirTarget;  // Output file for redirection
int flagParallel;   // True if parallel execution (&&)
int flagSequential; // True if sequential execution (##)
int flagRedirect;   // True if output redirection (>)

// ================= UTILITY FUNCTION ===================
static void trim(char *s)
{
    if (!s)
        return;

    // left trim
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n')
        p++;
    memmove(s, p, strlen(p) + 1);

    // right trim
    for (int i = (int)strlen(s) - 1; i >= 0 && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n'); --i)
        s[i] = '\0';
}

// ================= PARSE INPUT ===================
parseInput()
{
    // Reset all flags
    flagParallel = flagSequential = flagRedirect = 0;
    taskCounter = 0;
    redirTarget = NULL;

    // Free any previously allocated commands
    if (parsedTasks)
    {
        for (int i = 0; i < taskCounter; i++)
            free(parsedTasks[i]);
        free(parsedTasks);
        parsedTasks = NULL;
    }

    // --------- Redirection ---------
    char *redirPos = strstr(rawInput, ">");
    if (redirPos)
    {
        flagRedirect = 1;
        *redirPos = '\0';
        redirTarget = redirPos + 1;
        trim(redirTarget);
        trim(rawInput);

        parsedTasks = malloc(sizeof(char *));
        parsedTasks[0] = strdup(rawInput);
        taskCounter = 1;
        return;
    }

    // --------- Parallel execution ---------
    if (strstr(rawInput, "&&"))
    {
        flagParallel = 1;

        char *dup = strdup(rawInput);
        char *token, *save;
        taskCounter = 0;

        // Count commands
        char *countCopy = strdup(rawInput);
        token = strtok_r(countCopy, "&", &save);
        while (token)
        {
            trim(token);
            if (strlen(token) > 0)
                taskCounter++;
            token = strtok_r(NULL, "&", &save);
        }
        free(countCopy);

        // Extract commands
        parsedTasks = malloc(sizeof(char *) * taskCounter);
        int idx = 0;
        token = strtok_r(dup, "&", &save);
        while (token)
        {
            trim(token);
            if (strlen(token) > 0)
                parsedTasks[idx++] = strdup(token);
            token = strtok_r(NULL, "&", &save);
        }
        free(dup);
        return;
    }

    // --------- Sequential execution ---------
    if (strstr(rawInput, "##"))
    {
        flagSequential = 1;

        char *dup = strdup(rawInput);
        char *token, *save;
        taskCounter = 0;

        // Count
        char *countCopy = strdup(rawInput);
        token = strtok_r(countCopy, "#", &save);
        while (token)
        {
            trim(token);
            if (strlen(token) > 0)
                taskCounter++;
            token = strtok_r(NULL, "#", &save);
        }
        free(countCopy);

        // Extract
        parsedTasks = malloc(sizeof(char *) * taskCounter);
        int idx = 0;
        token = strtok_r(dup, "#", &save);
        while (token)
        {
            trim(token);
            if (strlen(token) > 0)
                parsedTasks[idx++] = strdup(token);
            token = strtok_r(NULL, "#", &save);
        }
        free(dup);
        return;
    }

    // --------- Single command ---------
    parsedTasks = malloc(sizeof(char *));
    parsedTasks[0] = strdup(rawInput);
    trim(parsedTasks[0]);
    taskCounter = 1;
}

// Helper: convert command into argv[]
char **makeArgv(char *cmd)
{
    if (!cmd)
        return NULL;

    char **argv = malloc(sizeof(char *) * 64);
    char *dup = strdup(cmd);
    int i = 0;

    char *token, *save;
    token = strtok_r(dup, " \t", &save);
    while (token && i < 63)
    {
        argv[i++] = strdup(token);
        token = strtok_r(NULL, " \t", &save);
    }
    argv[i] = NULL;

    free(dup);
    return (i > 0) ? argv : NULL;
}

void freeArgv(char **argv)
{
    if (!argv)
        return;
    for (int i = 0; argv[i]; i++)
        free(argv[i]);
    free(argv);
}

// ================= EXECUTION FUNCTIONS ===================
void executeCommand(char **args)
{
    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork failed");
        return;
    }
    else if (pid == 0) // child
    {
        if (execvp(args[0], args) == -1)
        {
            perror("Command not found");
            exit(1); // important: terminate child
        }
    }
    else // parent
    {
        wait(NULL); // wait for child to finish
    }
}

void executeParallelCommands()
{
    pid_t pids[taskCounter];

    for (int i = 0; i < taskCounter; i++)
    {
        char **argv = makeArgv(parsedTasks[i]);
        if (!argv)
        {
            pids[i] = -1;
            continue;
        }

        if (strcmp(argv[0], "cd") == 0)
        {
            if (!argv[1])
                chdir(getenv("HOME"));
            else if (chdir(argv[1]) != 0)
                perror("cd");
            freeArgv(argv);
            pids[i] = -1;
            continue;
        }

        pid_t pid = fork();
        if (pid == 0)
        {
            execvp(argv[0], argv);
            printf("Shell: Invalid command\n");
            exit(1);
        }
        else
            pids[i] = pid;

        freeArgv(argv);
    }

    for (int i = 0; i < taskCounter; i++)
        if (pids[i] > 0)
            waitpid(pids[i], NULL, 0);
}

void executeSequentialCommands()
{
    for (int i = 0; i < taskCounter; i++)
    {
        char **argv = makeArgv(parsedTasks[i]);
        if (!argv)
            continue;

        if (strcmp(argv[0], "cd") == 0)
        {
            if (!argv[1])
                chdir(getenv("HOME"));
            else if (chdir(argv[1]) != 0)
                perror("cd");
            freeArgv(argv);
            continue;
        }

        pid_t pid = fork();
        if (pid == 0)
        {
            execvp(argv[0], argv);
            printf("Shell: Invalid command\n");
            exit(1);
        }
        else
            wait(NULL);

        freeArgv(argv);
    }
}

void executeCommandRedirection()
{
    char **argv = makeArgv(parsedTasks[0]);
    if (!argv)
        return;

    if (strcmp(argv[0], "cd") == 0)
    {
        if (!argv[1])
            chdir(getenv("HOME"));
        else if (chdir(argv[1]) != 0)
            perror("cd");
        freeArgv(argv);
        return;
    }

    pid_t pid = fork();
    if (pid == 0)
    {
        int fd = open(redirTarget, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd == -1)
        {
            perror("open");
            exit(1);
        }
        dup2(fd, STDOUT_FILENO);
        close(fd);

        execvp(argv[0], argv);
        printf("Shell: Invalid command\n");
        exit(1);
    }
    else
        wait(NULL);

    freeArgv(argv);
}

int main()
{
    size_t bufSize = 1024;
    char *cwd = malloc(1024);
    rawInput = malloc(bufSize);

    while (1)
    {
        if (getcwd(cwd, 1024))
            printf("%s$", cwd);
        else
            printf("myshell$");

        ssize_t n = getline(&rawInput, &bufSize, stdin);
        if (n == -1)
            break;

        if (rawInput[n - 1] == '\n')
            rawInput[n - 1] = '\0';
        trim(rawInput);

        if (strlen(rawInput) == 0)
            continue;

        parseInput();

        if (taskCounter > 0 && strcmp(parsedTasks[0], "exit") == 0)
        {
            printf("Exiting shell...\n");
            break;
        }

        if (flagParallel)
            executeParallelCommands();
        else if (flagSequential)
            executeSequentialCommands();
        else if (flagRedirect)
            executeCommandRedirection();
        else
            executeCommand();
    }

    free(cwd);
    free(rawInput);
    if (parsedTasks)
    {
        for (int i = 0; i < taskCounter; i++)
            free(parsedTasks[i]);
        free(parsedTasks);
    }
    return 0;
}
