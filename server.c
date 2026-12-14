
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 8087
#define BUFFER_SIZE 1024
#define IP INADDR_ANY

int clients[2] = {-1, -1};

char board[3][3];
int turn = 0;
int game_started = 0;
int game_over = 0;

void print_board(char board[][3]) {
    int a = 0;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (board[i][j] == ' ') {
                printf("%d", a);
            } 
            else {
                printf("%c", board[i][j]);
            }
            if (j < 2) {
                printf(" | ");
            }
            a++;
        }
        printf("\n");

        if (i < 2) {
            printf("--+---+--\n");
        }
    }
}

int send_message(int fd, const char *message) {
    int length = strlen(message);
    int sent = 0;

    while (sent < length) {
        int result = send(fd, message + sent, length - sent, 0);

        if (result <= 0) {
            return -1;
        }

        sent += result;
    }

    return 0;
}

void broadcast(const char *message) {

    for (int i = 0; i < 2; ++i) {
        if (clients[i] != -1) {
            send_message(clients[i], message);
        }
    }
}

void send_state(char turn) {
    char message[BUFFER_SIZE];
    char cells[10];

    int k = 0;

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (board[i][j] == ' ') {
                cells[k++] = '.';
            } 
            else {
                cells[k++] = board[i][j];
            }
        }
    }

    cells[9] = '\0';

    snprintf(message, sizeof(message),
             "STATE %s %c\n", cells, turn);

    broadcast(message);
}

int check_winner(void) {
    for (int i = 0; i < 3; ++i) {
        if (board[i][0] == board[i][1] &&
            board[i][1] == board[i][2] &&
            board[i][0] != ' ') {
            return board[i][0];
        }

        if (board[0][i] == board[1][i] &&
            board[1][i] == board[2][i] &&
            board[0][i] != ' ') {
            return board[0][i];
        }
    }

    if (board[0][0] == board[1][1] &&
        board[1][1] == board[2][2] &&
        board[1][1] != ' ') {
        return board[1][1];
    }

    if (board[0][2] == board[1][1] &&
        board[1][1] == board[2][0] &&
        board[1][1] != ' ') {
        return board[1][1];
    }

    return 0;
}

int board_full(void) {
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (board[i][j] == ' ') {
                return 0;
            }
        }
    }

    return 1;
}


void handle_move(int player, char *message) {
    int position;

    if (sscanf(message, "MOVE %d", &position) != 1) {
        send_message(clients[player], "ERROR INVALID MOVE\n");
        return;
    }

    if (player != turn) {
        send_message(clients[player], "ERROR NOT YOUR TURN\n");
        return;
    }

    if (position < 0 || position > 8) {
        send_message(clients[player], "ERROR INVALID MOVE\n");
        return;
    }

    int row = position / 3;
    int col = position % 3;

    if (board[row][col] != ' ') {
        send_message(clients[player], "ERROR OCCUPIED\n");
        return;
    }

    if (player == 0) {
        board[row][col] = 'X';
    } 
    else {
        board[row][col] = 'O';
    }

    send_message(clients[player], "OK MOVE\n");

    printf("\n");
    print_board(board);

    int winner = check_winner();

    if (winner != 0) {
        send_state('-');

        char result[50];
        snprintf(result, sizeof(result), "END WIN %c\n", winner);
        broadcast(result);

        printf("Winner is %c\n", winner);
        game_over = 1;
        return;
    }

    if (board_full()) {
        send_state('-');
        broadcast("END DRAW\n");

        printf("Draw!\n");
        game_over = 1;
        return;
    }

    turn = 1 - turn;

    if (turn == 0) {
        send_state('X');
        printf("TURN X\n");
    } 
    else {
        send_state('O');
        printf("TURN O\n");
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <port>\n", argv[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    int port = atoi(argv[1]);

    int sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock == -1) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};

    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(IP);

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(sock);
        return 1;
    }

    if (listen(sock, 2) == -1) {
        perror("listen");
        close(sock);
        return 1;
    }

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            board[i][j] = ' ';
        }
    }

    printf("Server is waiting for players...\n");
    print_board(board);

    char buffers[2][BUFFER_SIZE] = {{0}};
    int lengths[2] = {0};

    while (!game_over) {
        fd_set readfds;
        FD_ZERO(&readfds);

        FD_SET(sock, &readfds);
        int max_fd = sock;

        for (int i = 0; i < 2; ++i) {
            if (clients[i] != -1) {
                FD_SET(clients[i], &readfds);

                if (clients[i] > max_fd) {
                    max_fd = clients[i];
                }
            }
        }

        int active = select(max_fd + 1, &readfds, NULL, NULL, NULL);

        if (active == -1) {
            continue;
        }

        if (FD_ISSET(sock, &readfds)) {
            struct sockaddr_in client_addr;
            socklen_t len = sizeof(client_addr);

            int new_client = accept(sock,
                                    (struct sockaddr *)&client_addr,
                                    &len);

            if (new_client != -1) {
                int player;

                if (clients[0] == -1) {
                    player = 0;
                } else if (clients[1] == -1) {
                    player = 1;
                } else {
                    send_message(new_client, "ERROR FULL\n");
                    close(new_client);
                    player = -1;
                }

                if (player != -1) {
                    clients[player] = new_client;

                    if (player == 0) {
                        send_message(new_client, "WELCOME X\n");
                        send_message(new_client, "WAIT\n");
                    } else {
                        send_message(new_client, "WELCOME O\n");
                    }

                    printf("Player %c connected\n",
                           player == 0 ? 'X' : 'O');
                }
            }
        }

        if (clients[0] != -1 &&
            clients[1] != -1 &&
            !game_started) {

            game_started = 1;
            turn = 0;

            printf("\nGame started!\n");
            printf("TURN X\n");
            print_board(board);

            send_state('X');
        }

        for (int i = 0; i < 2; ++i) {
            if (clients[i] != -1 &&
                FD_ISSET(clients[i], &readfds)) {

                char temp[BUFFER_SIZE];

                int n = recv(clients[i], temp, sizeof(temp), 0);

                if (n <= 0) {
                    printf("Player %c disconnected\n",
                           i == 0 ? 'X' : 'O');

                    close(clients[i]);
                    clients[i] = -1;

                    if (game_started && !game_over) {
                        broadcast("END DISCONNECT\n");
                        game_over = 1;
                    }

                    continue;
                }

                for (int j = 0; j < n; ++j) {
                    if (temp[j] == '\n') {
                        buffers[i][lengths[i]] = '\0';

                        if (game_started && !game_over) {
                            handle_move(i, buffers[i]);
                        }

                        lengths[i] = 0;
                    } else if (lengths[i] < BUFFER_SIZE - 1) {
                        buffers[i][lengths[i]++] = temp[j];
                    }
                }
            }
        }
    }
}
