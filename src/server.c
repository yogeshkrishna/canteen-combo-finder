#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "canteen.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET Socket;
#define close_socket closesocket
#else
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Socket;
#define INVALID_SOCKET (-1)
#define close_socket close
#endif

typedef struct {
    const char *url;
    const char *file;
    const char *type;
} Asset;

static const Asset assets[] = {
    {"/",                     "web/index.html",       "text/html; charset=utf-8"},
    {"/styles.css",           "web/styles.css",       "text/css; charset=utf-8"},
    {"/app.js",               "web/app.js",           "text/javascript; charset=utf-8"},
    {"/assets/stall.webp",    "web/assets/stall.webp", "image/webp"},
    {"/assets/bricolage.woff2", "web/assets/bricolage.woff2", "font/woff2"},
};

static bool send_bytes(Socket socket, const char *bytes, int length) {
    while (length > 0) {
        int sent = (int)send(socket, bytes, length, 0);
        if (sent <= 0) {
            return false;
        }
        bytes += sent;
        length -= sent;
    }
    return true;
}

static bool send_header(Socket socket, const char *status, const char *type, size_t length) {
    char header[256];
    int written = snprintf(header, sizeof header,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, type, length);
    return written > 0 && (size_t)written < sizeof header && send_bytes(socket, header, written);
}

static void send_json(Socket socket, const char *status, const char *json) {
    size_t length = strlen(json);
    if (send_header(socket, status, "application/json; charset=utf-8", length)) {
        send_bytes(socket, json, (int)length);
    }
}

static void send_asset(Socket socket, const Asset *asset) {
    FILE *file = fopen(asset->file, "rb");
    if (file == NULL) {
        send_json(socket, "404 Not Found", "{\"error\":\"File not found.\"}");
        return;
    }

    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0) {
        length = ftell(file);
    }
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot read file.\"}");
        fclose(file);
        return;
    }

    if (send_header(socket, "200 OK", asset->type, (size_t)length)) {
        char buffer[4096];
        size_t received;
        while ((received = fread(buffer, 1, sizeof buffer, file)) > 0) {
            if (!send_bytes(socket, buffer, (int)received)) {
                break;
            }
        }
    }
    fclose(file);
}

static void send_menu(Socket socket) {
    char json[4096];
    size_t length = (size_t)snprintf(json, sizeof json, "{\"maxBudget\":%d,\"items\":[", MAX_BUDGET);
    for (int id = 0; id < MENU_SIZE; ++id) {
        const MenuItem *item = &menu[id];
        int written = snprintf(json + length, sizeof json - length,
            "%s{\"id\":%d,\"name\":\"%s\",\"category\":\"%s\",\"icon\":\"%s\",\"price\":%d}",
            id == 0 ? "" : ",", id, item->name, item->category, item->icon, item->price);
        if (written < 0 || (size_t)written >= sizeof json - length - 2) {
            send_json(socket, "500 Internal Server Error", "{\"error\":\"Cannot load menu.\"}");
            return;
        }
        length += (size_t)written;
    }
    memcpy(json + length, "]}", 3);
    send_json(socket, "200 OK", json);
}

static bool read_int(const char *text, int minimum, int maximum, int *value, const char **after) {
    if (*text < '0' || *text > '9') {
        return false;
    }
    errno = 0;
    char *end;
    long number = strtol(text, &end, 10);
    if (errno == ERANGE || number < minimum || number > maximum) {
        return false;
    }
    *value = (int)number;
    *after = end;
    return true;
}

static bool read_combo_query(const char *query, int *budget, int *count) {
    *budget = -1;
    *count = -1;
    while (query != NULL) {
        const char *end;
        if (strncmp(query, "budget=", 7) == 0 && *budget == -1) {
            if (!read_int(query + 7, 0, MAX_BUDGET, budget, &end)) {
                return false;
            }
        } else if (strncmp(query, "count=", 6) == 0 && *count == -1) {
            if (!read_int(query + 6, 1, MENU_SIZE, count, &end)) {
                return false;
            }
        } else {
            return false;
        }

        if (*end == '\0') {
            break;
        }
        if (*end != '&') {
            return false;
        }
        query = end + 1;
    }
    return *budget >= 0 && *count >= 1;
}

static void send_combo(Socket socket, const char *query) {
    int budget, count;
    if (!read_combo_query(query, &budget, &count)) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Enter a whole-rupee budget and a valid item count.\"}");
        return;
    }

    char json[256];
    Combo combo;
    if (find_combo(budget, count, &combo)) {
        int length = snprintf(json, sizeof json,
            "{\"found\":true,\"total\":%d,\"left\":%d,\"ids\":[", combo.total, budget - combo.total);
        for (int index = 0; index < count; ++index) {
            length += snprintf(json + length, sizeof json - (size_t)length,
                "%s%d", index == 0 ? "" : ",", combo.item_ids[index]);
        }
        memcpy(json + length, "]}", 3);
    } else {
        snprintf(json, sizeof json, "{\"found\":false,\"minimum\":%d}", minimum_budget(count));
    }
    send_json(socket, "200 OK", json);
}

static void handle_request(Socket socket) {
    char request[4096] = "";
    size_t length = 0;
    while (strstr(request, "\r\n\r\n") == NULL && length + 1 < sizeof request) {
        int received = (int)recv(socket, request + length, (int)(sizeof request - length - 1), 0);
        if (received <= 0) {
            return;
        }
        length += (size_t)received;
        request[length] = '\0';
    }

    char *line_end = strstr(request, "\r\n");
    if (line_end == NULL || strstr(request, "\r\n\r\n") == NULL) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid HTTP request.\"}");
        return;
    }
    *line_end = '\0';

    char method[16], path[1024], version[16], extra;
    if (sscanf(request, "%15s %1023s %15s %c", method, path, version, &extra) != 3 ||
            (strcmp(version, "HTTP/1.1") != 0 && strcmp(version, "HTTP/1.0") != 0)) {
        send_json(socket, "400 Bad Request", "{\"error\":\"Invalid HTTP request.\"}");
        return;
    }
    if (strcmp(method, "GET") != 0) {
        send_json(socket, "405 Method Not Allowed", "{\"error\":\"This server accepts GET requests.\"}");
        return;
    }

    char *query = strchr(path, '?');
    if (query != NULL) {
        *query++ = '\0';
    }
    if (strcmp(path, "/api/menu") == 0) {
        send_menu(socket);
        return;
    }
    if (strcmp(path, "/api/combo") == 0) {
        send_combo(socket, query);
        return;
    }
    for (size_t index = 0; index < sizeof assets / sizeof assets[0]; ++index) {
        if (strcmp(path, assets[index].url) == 0) {
            send_asset(socket, &assets[index]);
            return;
        }
    }
    send_json(socket, "404 Not Found", "{\"error\":\"Page not found.\"}");
}

static void set_client_timeouts(Socket socket) {
#ifdef _WIN32
    DWORD timeout = 1500;
#else
    struct timeval timeout = {.tv_sec = 1, .tv_usec = 500000};
#endif
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof timeout);
}

static int serve(int port) {
    Socket server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        fputs("Could not create the canteen server socket.\n", stderr);
        return 1;
    }
#ifndef _WIN32
    const int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif

    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(server, (const struct sockaddr *)&address, sizeof address) != 0 || listen(server, 16) != 0) {
        fprintf(stderr, "Could not listen on port %d. Try another port.\n", port);
        close_socket(server);
        return 1;
    }

    printf("Canteen Combo Finder is open at http://127.0.0.1:%d/\n", port);
    fflush(stdout);
    for (;;) {
        Socket client = accept(server, NULL, NULL);
        if (client == INVALID_SOCKET) {
            break;
        }
        set_client_timeouts(client);
        handle_request(client);
        close_socket(client);
    }

    close_socket(server);
    return 1;
}

int main(int argc, char **argv) {
    int port = 8765;
    const char *end;
    if (argc > 2 || (argc == 2 && (!read_int(argv[1], 1, 65535, &port, &end) || *end != '\0'))) {
        fputs("Usage: canteen [port]\n", stderr);
        return 1;
    }

#ifdef _WIN32
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) {
        fputs("Could not start Winsock.\n", stderr);
        return 1;
    }
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    int status = serve(port);
#ifdef _WIN32
    WSACleanup();
#endif
    return status;
}
