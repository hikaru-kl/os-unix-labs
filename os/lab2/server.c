
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <stdint.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>

#include <netinet/in.h>
#include <arpa/inet.h>

#define SERVER_PORT 8080
#define BACKLOG 16
#define BUFFER_SIZE 4096

static volatile sig_atomic_t was_sighup = 0;

static void sighup_handler(int signal_number)
{
    (void)signal_number;
    was_sighup = 1;
}

static int create_server_socket(void)
{
    int server_fd;
    int reuse = 1;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("socket");
        return -1;
    }

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return -1;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(SERVER_PORT);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        close(server_fd);
        return -1;
    }

    if (listen(server_fd, BACKLOG) == -1) {
        perror("listen");
        close(server_fd);
        return -1;
    }

    if (server_fd >= FD_SETSIZE) {
        fprintf(stderr, "Server descriptor exceeds FD_SETSIZE\n");
        close(server_fd);
        return -1;
    }

    return server_fd;
}

static int run_server(int server_fd, const sigset_t *wait_mask)
{
    int client_fd = -1;
    char buffer[BUFFER_SIZE];

    printf("Server is listening on port %d\n", SERVER_PORT);
    printf("Waiting for connections and SIGHUP...\n\n");

    while (1) {

        fd_set read_fds;

        FD_ZERO(&read_fds);

        FD_SET(server_fd, &read_fds);

        int max_fd = server_fd;

        if (client_fd != -1) {
            FD_SET(client_fd, &read_fds);

            if (client_fd > max_fd) {
                max_fd = client_fd;
            }
        }

        int result = pselect(
            max_fd + 1,
            &read_fds,
            NULL,
            NULL,
            NULL,
            wait_mask
        );

        if (was_sighup) {
            was_sighup = 0;
            printf("\n[SIGNAL] Received SIGHUP!\n");
            fflush(stdout);
        }

        if (result == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("pselect");
            break;
        }

        if (FD_ISSET(server_fd, &read_fds)) {

            struct sockaddr_in client_address;
            socklen_t address_length = sizeof(client_address);

            int new_fd = accept(
                server_fd,
                (struct sockaddr *)&client_address,
                &address_length
            );

            if (new_fd == -1) {
                if (errno == EINTR) {
                    continue;
                }

                perror("accept");
            } else {

                char ip[INET_ADDRSTRLEN];

                if (inet_ntop(AF_INET,
                              &client_address.sin_addr,
                              ip, sizeof(ip)) == NULL) {
                    snprintf(ip, sizeof(ip), "unknown");
                }

                printf("[CONNECTION] New connection from %s:%u\n",
                       ip, (unsigned)ntohs(client_address.sin_port));

                if (client_fd == -1 && new_fd < FD_SETSIZE) {

                    client_fd = new_fd;

                    printf("[CONNECTION] Client accepted (fd=%d)\n",
                           client_fd);

                } else {

                    printf("[CONNECTION] Connection rejected\n");

                    close(new_fd);
                }

                fflush(stdout);
            }
        }

        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds)) {

            ssize_t received = recv(
                client_fd,
                buffer,
                sizeof(buffer),
                0
            );

            if (received > 0) {

                printf("[DATA] Received %zd bytes\n", received);

            } else if (received == 0) {

                printf("[CONNECTION] Client disconnected\n");

                close(client_fd);
                client_fd = -1;

            } else {

                if (errno == EINTR) {
                    continue;
                }

                perror("recv");

                close(client_fd);
                client_fd = -1;
            }

            fflush(stdout);
        }
    }

    if (client_fd != -1) {
        close(client_fd);
    }

    return -1;
}

int main(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));

    action.sa_handler = sighup_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    sigset_t blocked_mask;
    sigset_t original_mask;
    sigset_t wait_mask;

    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);

    if (sigprocmask(SIG_BLOCK, &blocked_mask,
                    &original_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    wait_mask = original_mask;
    sigdelset(&wait_mask, SIGHUP);

    int server_fd = create_server_socket();

    if (server_fd == -1) {
        sigprocmask(SIG_SETMASK, &original_mask, NULL);
        return EXIT_FAILURE;
    }

    run_server(server_fd, &wait_mask);

    close(server_fd);

    if (sigprocmask(SIG_SETMASK, &original_mask, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    printf("Server stopped.\n");

    return EXIT_SUCCESS;
}

