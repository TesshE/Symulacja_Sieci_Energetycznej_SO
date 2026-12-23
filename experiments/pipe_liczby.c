#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

// rodzic wysyla liczby 1..5, dziecko je wypisuje
int main(void) {
    int fd[2];
    if (pipe(fd) == -1) {
        perror("pipe");
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // dziecko tylko czyta, wiec zamykam koniec do pisania
        close(fd[1]);
        int x;
        ssize_t n;
        while ((n = read(fd[0], &x, sizeof x)) > 0) {
            printf("dziecko: %d\n", x);
        }
        if (n == -1) perror("read");
        close(fd[0]);
        // _exit nie oprozni bufora printf, wiec robie to recznie
        fflush(stdout);
        _exit(0);
    }

    // rodzic tylko pisze, wiec zamykam koniec do czytania
    close(fd[0]);
    for (int i = 1; i <= 5; i++) {
        if (write(fd[1], &i, sizeof i) == -1) {
            perror("write");
            break;
        }
    }
    // bez tego dziecko czekaloby w read w nieskonczonosc
    close(fd[1]);

    waitpid(pid, NULL, 0);
    return 0;
}
