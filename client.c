#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <arpa/inet.h>

#define BUFFER_SIZE 1024

int send_message(int fd, const char *message) {
    int length = strlen(message);
    int sent = 0;

    while (sent < length) {
        int n = send(fd, message + sent, length - sent, 0);

        if (n <= 0) {
            return -1;
        }

        sent += n;
    }

    return 0;
}

void print_board(char board[]) {
    int a = 0;

    printf("\n");

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (board[a] == '.') {
                printf("%d", a);
            } else {
                printf("%c", board[a]);
            }

            if (j < 2) {
                printf(" | ");
            }
            a++;
        }

        printf("\n");

        if (i < 2) {
            printf("---------\n");
        }
    }

    printf("\n");
}

void handle_server_message(char *message, char *my_symbol, char *current_turn, char board[], int *my_turn, int *game_finished) {
    if (strncmp(message, "WELCOME ", 8) == 0) {
        *my_symbol = message[8];
        printf("You are %c\n", *my_symbol);
    }

    else if (strcmp(message, "WAIT") == 0) {
        printf("Waiting for the second player...\n");
    }

    else if (strncmp(message, "STATE ", 6) == 0) {
        char new_board[10];
        char turn;

        if (sscanf(message, "STATE %9s %c", new_board, &turn) == 2) {
            strcpy(board, new_board);
            *current_turn = turn;

            print_board(board);

            printf("Your symbol: %c\n", *my_symbol);
            printf("Current turn: %c\n", *current_turn);

            *my_turn = (*current_turn == *my_symbol);

            if (*my_turn) {
                printf("Your turn! Enter position (0-8): ");
                fflush(stdout);
            } else {
                printf("Waiting for the other player...\n");
            }
        }
    }

    else if (strcmp(message, "OK MOVE") == 0) {
        printf("Move accepted.\n");
    }

    else if (strncmp(message, "ERROR ", 6) == 0) {
        printf("%s\n", message);

        *my_turn = (*current_turn == *my_symbol);

        if (*my_turn) {
            printf("Try again. Enter position (0-8): ");
            fflush(stdout);
        }
    }

    else if (strncmp(message, "END WIN ", 8) == 0) {
        printf("\nGame over! Winner is %c\n", message[8]);
        *game_finished = 1;
    }

    else if (strcmp(message, "END DRAW") == 0) {
        printf("\nGame over! Draw!\n");
        *game_finished = 1;
    }

    else if (strcmp(message, "END DISCONNECT") == 0) {
        printf("\nThe other player disconnected.\n");
        *game_finished = 1;
    }

    else if (strcmp(message, "ERROR FULL") == 0) {
        printf("Server is full.\n");
        *game_finished = 1;
    }
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        printf("Usage: %s <IP> <PORT>\n", argv[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    int port = atoi(argv[2]);

    int sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in addr = {0};

    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, argv[1], &addr.sin_addr) != 1) {
        printf("Invalid IP address\n");
        close(sock);
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(sock);
        return 1;
    }

    printf("Connected to server!\n");

    char my_symbol = '\0';
    char current_turn = '-';
    char board[9] = ".........";

    int my_turn = 0;
    int game_finished = 0;

    char buffer[BUFFER_SIZE];
    int length = 0;

    while (!game_finished) {
        fd_set readfds;

        FD_ZERO(&readfds);
        FD_SET(sock, &readfds);

        int max_fd = sock;

        if (my_turn) {
            FD_SET(STDIN_FILENO, &readfds);

            if (STDIN_FILENO > max_fd) {
                max_fd = STDIN_FILENO;
            }
        }

        int active = select(max_fd + 1, &readfds, NULL, NULL, NULL);

        if (active == -1) {
            perror("select");
            break;
        }

        if (FD_ISSET(sock, &readfds)) {
            char temp[BUFFER_SIZE];

            int n = recv(sock, temp, sizeof(temp), 0);

            if (n <= 0) {
                printf("Server disconnected.\n");
                break;
            }

            for (int i = 0; i < n; ++i) {
                if (temp[i] == '\n') {
                    buffer[length] = '\0';

                    handle_server_message(
                        buffer,
                        &my_symbol,
                        &current_turn,
                        board,
                        &my_turn,
                        &game_finished
                    );

                    length = 0;

                    if (game_finished) {
                        break;
                    }
                } else if (length < BUFFER_SIZE - 1) {
                    buffer[length++] = temp[i];
                }
            }
        }

        if (!game_finished &&
            my_turn &&
            FD_ISSET(STDIN_FILENO, &readfds)) {

            char input[BUFFER_SIZE];

            if (fgets(input, sizeof(input), stdin) == NULL) {
                break;
            }

            int num = atoi(input);

            if (num >= 0 && num <= 8) {
                char message[BUFFER_SIZE];

                snprintf(message, sizeof(message), "MOVE %d\n", num);

                if (send_message(sock, message) == -1) {
                    printf("Send failed.\n");
                    break;
                }

                my_turn = 0;
            } else {
                printf("Enter a number from 0 to 8: ");
                fflush(stdout);
            }
        }
    }

    close(sock);

    return 0;
}
