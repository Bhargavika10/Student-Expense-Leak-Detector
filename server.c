#ifdef _WIN32
    #define _CRT_SECURE_NO_WARNINGS
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET closesocket
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    typedef int socket_t;
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR -1
    #define CLOSE_SOCKET close
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define PORT 8080
#define BUFFER_SIZE 65536
#define DATA_FILE "student_data.json"

/* Structure to hold C-calculated financial analysis */
typedef struct {
    int expense_count;
    double total_budget;
    double total_spent;
    double remaining_balance;
    double want_spent;
    int leak_score;
    char status[16];
    char top_category[32];
} AnalysisResult;

/* Case-insensitive prefix comparison (cross-platform) */
int starts_with_ci(const char *str, const char *prefix) {
    while (*prefix) {
        if (tolower((unsigned char)*str) != tolower((unsigned char)*prefix)) {
            return 0;
        }
        str++;
        prefix++;
    }
    return 1;
}

/* Extract Content-Length from HTTP headers */
int get_content_length(const char *headers) {
    const char *p = headers;
    while (*p) {
        if ((p == headers || *(p - 1) == '\n') && starts_with_ci(p, "content-length:")) {
            return atoi(p + 15);
        }
        p++;
    }
    return 0;
}

/* Extract a numeric value for a given JSON key inside a slice */
int extract_json_number(const char *start, const char *end, const char *key, double *out_val) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(start, pattern);
    if (!pos || pos >= end) return 0;

    pos = strchr(pos + strlen(pattern), ':');
    if (!pos || pos >= end) return 0;
    pos++;

    while (pos < end && (*pos == ' ' || *pos == '\t' || *pos == '"')) pos++;
    if (pos < end && (isdigit((unsigned char)*pos) || *pos == '-')) {
        *out_val = atof(pos);
        return 1;
    }
    return 0;
}

/* Extract a string value for a given JSON key inside a slice */
int extract_json_string(const char *start, const char *end, const char *key, char *out_str, size_t max_len) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(start, pattern);
    if (!pos || pos >= end) return 0;

    pos = strchr(pos + strlen(pattern), ':');
    if (!pos || pos >= end) return 0;
    pos = strchr(pos, '"');
    if (!pos || pos >= end) return 0;
    pos++;

    const char *close_quote = strchr(pos, '"');
    if (!close_quote || close_quote > end) return 0;

    size_t len = (size_t)(close_quote - pos);
    if (len >= max_len) len = max_len - 1;
    strncpy(out_str, pos, len);
    out_str[len] = '\0';
    return 1;
}

/* Core C Business Logic: Parse JSON objects and compute budget & leak score */
AnalysisResult analyze_expenses_in_c(const char *json) {
    AnalysisResult res;
    memset(&res, 0, sizeof(res));
    strcpy(res.status, "NORMAL");
    strcpy(res.top_category, "None");

    const char *categories[5] = {"Snacks", "Travel", "Stationery", "Drinks", "Other"};
    double cat_totals[5] = {0.0, 0.0, 0.0, 0.0, 0.0};

    const char *p = json;
    while ((p = strchr(p, '{')) != NULL) {
        const char *end = strchr(p + 1, '}');
        if (!end) break;

        /* Check if this JSON object represents a profile budget */
        double b_val = 0.0;
        if (extract_json_number(p, end, "budget", &b_val) && b_val > 0) {
            res.total_budget = b_val;
        }

        /* Check if this JSON object represents an expense item */
        double amt = 0.0;
        char cat[32] = "";
        char type[16] = "";
        if (extract_json_number(p, end, "amount", &amt) &&
            extract_json_string(p, end, "category", cat, sizeof(cat))) {
            res.expense_count++;
            res.total_spent += amt;

            if (extract_json_string(p, end, "type", type, sizeof(type)) &&
                starts_with_ci(type, "Want")) {
                res.want_spent += amt;
            }

            int matched = 0;
            for (int i = 0; i < 4; i++) {
                if (starts_with_ci(cat, categories[i])) {
                    cat_totals[i] += amt;
                    matched = 1;
                    break;
                }
            }
            if (!matched) cat_totals[4] += amt;
        }
        p = end + 1;
    }

    res.remaining_balance = res.total_budget - res.total_spent;

    /* Determine spending status */
    if (res.total_budget > 0.0) {
        if (res.total_spent > res.total_budget) {
            strcpy(res.status, "OVERSPENT");
        } else if ((res.remaining_balance / res.total_budget) <= 0.20) {
            strcpy(res.status, "CAUTION");
        }
    }

    /* Find highest spending category */
    double max_cat = 0.0;
    for (int i = 0; i < 5; i++) {
        if (cat_totals[i] > max_cat) {
            max_cat = cat_totals[i];
            strcpy(res.top_category, categories[i]);
        }
    }

    /* Calculate Leak Score (0 to 100) */
    if (res.total_spent > 0.0) {
        double want_pts = (res.want_spent / res.total_spent) * 50.0;
        double cat_pts = (max_cat / res.total_spent) * 20.0;
        double budget_pts = 0.0;
        if (res.total_budget > 0.0) {
            budget_pts = (res.total_spent / res.total_budget) * 30.0;
            if (budget_pts > 30.0) budget_pts = 30.0;
        }
        int score = (int)(want_pts + cat_pts + budget_pts + 0.5);
        if (score > 100) score = 100;
        if (score < 0) score = 0;
        res.leak_score = score;
    }

    return res;
}

/* File Persistence: Save JSON payload to local disk */
int save_data_to_file(const char *data) {
    FILE *fp = fopen(DATA_FILE, "w");
    if (!fp) return 0;
    fputs(data, fp);
    fclose(fp);
    return 1;
}

/* File Persistence: Load JSON payload from local disk */
size_t load_data_from_file(char *buffer, size_t max_len) {
    FILE *fp = fopen(DATA_FILE, "r");
    if (!fp) return 0;
    size_t bytes = fread(buffer, 1, max_len - 1, fp);
    buffer[bytes] = '\0';
    fclose(fp);
    return bytes;
}

/* Send HTTP response with CORS headers */
void send_http_response(socket_t client, int status_code, const char *status_text, const char *body) {
    char header[1024];
    int body_len = (int)strlen(body);
    int header_len = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %d\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
        "Access-Control-Allow-Private-Network: true\r\n"
        "Connection: close\r\n\r\n",
        status_code, status_text, body_len
    );
    send(client, header, header_len, 0);
    if (body_len > 0) {
        send(client, body, body_len, 0);
    }
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Failed to initialize Winsock.\n");
        return 1;
    }
#endif

    socket_t server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        printf("Socket creation failed.\n");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        printf("Bind failed on port %d. Is another server already running?\n", PORT);
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    if (listen(server_fd, 10) == SOCKET_ERROR) {
        printf("Listen failed.\n");
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    printf("====================================================\n");
    printf(" Student Expense Leak Detector - C REST API Server\n");
    printf(" Running on: http://localhost:%d\n", PORT);
    printf(" Storage File: %s\n", DATA_FILE);
    printf(" Press Ctrl + C in terminal to stop the server.\n");
    printf("====================================================\n\n");

    char *request = (char *)malloc(BUFFER_SIZE);
    char *file_buf = (char *)malloc(BUFFER_SIZE);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        socket_t client = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client == INVALID_SOCKET) continue;

        int total_read = 0;
        char *body_start = NULL;
        int content_length = 0;

        /* Read HTTP headers and full body */
        while (total_read < BUFFER_SIZE - 1) {
            int r = recv(client, request + total_read, BUFFER_SIZE - 1 - total_read, 0);
            if (r <= 0) break;
            total_read += r;
            request[total_read] = '\0';

            if (!body_start) {
                body_start = strstr(request, "\r\n\r\n");
                if (body_start) {
                    body_start += 4;
                    content_length = get_content_length(request);
                }
            }
            if (body_start && (total_read - (int)(body_start - request)) >= content_length) {
                break;
            }
        }

        if (total_read <= 0) {
            CLOSE_SOCKET(client);
            continue;
        }

        char method[16] = {0};
        char path[256] = {0};
        sscanf(request, "%15s %255s", method, path);

        /* Handle Browser CORS Preflight */
        if (strcmp(method, "OPTIONS") == 0) {
            send_http_response(client, 204, "No Content", "");
        }
        /* Health Check Endpoint */
        else if (strcmp(method, "GET") == 0 && (strstr(path, "/health") || strstr(path, "/status"))) {
            printf("[GET %s] Health check OK\n", path);
            send_http_response(client, 200, "OK",
                "{\"status\":\"ok\",\"backend\":\"C REST Server\",\"port\":8080}");
        }
        /* Load Stored Data Endpoint */
        else if (strcmp(method, "GET") == 0 && strncmp(path, "/api", 4) == 0) {
            size_t len = load_data_from_file(file_buf, BUFFER_SIZE);
            printf("[GET %s] Loaded %zu bytes from %s\n", path, len, DATA_FILE);
            if (len > 0) {
                send_http_response(client, 200, "OK", file_buf);
            } else {
                send_http_response(client, 200, "OK", "{\"profiles\":{},\"empty\":true}");
            }
        }
        /* Save & Analyze Expenses Endpoint */
        else if ((strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0) && strncmp(path, "/api", 4) == 0) {
            const char *json_body = body_start ? body_start : "{}";
            AnalysisResult stats = analyze_expenses_in_c(json_body);
            save_data_to_file(json_body);

            printf("[POST %s] Saved to %s | Items: %d | Spent: Rs.%.2f | Leak Score: %d/100 (%s)\n",
                   path, DATA_FILE, stats.expense_count, stats.total_spent, stats.leak_score, stats.status);

            char resp[512];
            snprintf(
                resp, sizeof(resp),
                "{\"status\":\"saved\",\"expenseCount\":%d,\"totalSpent\":%.2f,"
                "\"remainingBalance\":%.2f,\"leakScore\":%d,\"spendingStatus\":\"%s\","
                "\"topCategory\":\"%s\"}",
                stats.expense_count, stats.total_spent, stats.remaining_balance,
                stats.leak_score, stats.status, stats.top_category
            );
            send_http_response(client, 200, "OK", resp);
        }
        /* Delete / Reset Data Endpoint */
        else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api", 4) == 0) {
            remove(DATA_FILE);
            printf("[DELETE %s] Cleared %s\n", path, DATA_FILE);
            send_http_response(client, 200, "OK", "{\"status\":\"deleted\"}");
        }
        else {
            send_http_response(client, 404, "Not Found", "{\"error\":\"Endpoint not found\"}");
        }

        CLOSE_SOCKET(client);
    }

    free(request);
    free(file_buf);
    CLOSE_SOCKET(server_fd);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}