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
