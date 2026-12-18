#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 5555

static volatile sig_atomic_t got_sighup = 0;

static void on_sighup(int signo)
{
    (void)signo;
    got_sighup = 1;
}

int main(void)
{
    int server_fd = -1, client_fd = -1;
    sigset_t block, old_mask, wait_mask;
    struct sigaction action = {0};

    sigemptyset(&block);
    sigaddset(&block, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &block, &old_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    action.sa_handler = on_sighup;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        goto cleanup;
    }
    wait_mask = old_mask;
    sigdelset(&wait_mask, SIGHUP);

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) { perror("socket"); goto cleanup; }
    if (server_fd >= FD_SETSIZE) {
        fprintf(stderr, "Слишком большой номер файлового дескриптора\n");
        goto cleanup;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        perror("setsockopt");
        goto cleanup;
    }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        goto cleanup;
    }
    if (listen(server_fd, 16) == -1) { perror("listen"); goto cleanup; }

    printf("Сервер слушает порт %d. PID: %ld\n", PORT, (long)getpid());

    for (;;) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        int max_fd = server_fd;
        if (client_fd != -1) {
            FD_SET(client_fd, &read_fds);
            if (client_fd > max_fd) max_fd = client_fd;
        }

        int ready = pselect(max_fd + 1, &read_fds, NULL, NULL, NULL, &wait_mask);
        int saved_errno = errno;

        if (got_sighup) {
            got_sighup = 0;
            puts("Получен сигнал SIGHUP");
        }
        if (ready == -1) {
            if (saved_errno == EINTR) continue;
            errno = saved_errno;
            perror("pselect");
            break;
        }

        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds)) {
            char buffer[1024];
            ssize_t n = recv(client_fd, buffer, sizeof(buffer), 0);
            if (n > 0) {
                printf("Получено байт: %zd\n", n);
            } else if (n == 0) {
                puts("Клиент отключился");
                close(client_fd);
                client_fd = -1;
            } else if (errno != EINTR) {
                perror("recv");
                close(client_fd);
                client_fd = -1;
            }
        }

        if (FD_ISSET(server_fd, &read_fds)) {
            int new_fd = accept(server_fd, NULL, NULL);
            if (new_fd == -1) {
                if (errno != EINTR) perror("accept");
                continue;
            }
            puts("Новое подключение");
            if (client_fd == -1 && new_fd < FD_SETSIZE) {
                client_fd = new_fd;
                puts("Соединение оставлено открытым");
            } else {
                close(new_fd);
            }
        }
    }

cleanup:
    if (client_fd != -1) close(client_fd);
    if (server_fd != -1) close(server_fd);
    if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
        perror("sigprocmask restore");
    }
    return EXIT_FAILURE;
}
