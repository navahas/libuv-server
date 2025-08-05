#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>

#define SERVER_PORT 7000
#define MAX_REQUEST_SIZE 8192
#define THREAD_POOL_SIZE 4

static int request_counter = 0;
/*static pthread_mutex_t counter_mutex = PTHREAD_MUTEX_INITIALIZER;*/

typedef struct {
    uv_tcp_t handle;
    char *buffer;
    size_t buffer_size;
    size_t buffer_pos;
    int headers_complete;
    int content_length;
    int body_received;
    char method[16];
    char path[256];
    char version[16];
    int request_id;
    uint64_t start_time;
} client_t;

typedef struct {
    char *data;
    size_t len;
} http_response_t;

typedef struct {
    client_t *client;
    uv_work_t work_req;
} work_data_t;

void alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    buf->base = (char*) malloc(suggested_size);
    buf->len = suggested_size;
}

void on_write(uv_write_t *req, int status) {
    if (status) {
        fprintf(stderr, "Write error: %s\n", uv_strerror(status));
    }
    http_response_t *response = (http_response_t*)req->data;
    if (response) {
        free(response->data);
        free(response);
    }
    free(req);
}

void on_close(uv_handle_t* handle) {
    client_t *client = (client_t*)handle;
    printf("  [MAIN] Client disconnected (Request #%d)\n", client->request_id);
    if (client->buffer) {
        free(client->buffer);
    }
    free(client);
}

uint64_t get_timestamp_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void log_request(int req_id, const char* method, const char* path, 
                 const char* stage, pthread_t thread_id, uint64_t elapsed) {
    printf("[REQ-%d] [THREAD-%lu] %s %s - %s (elapsed: %lums)\n", 
           req_id, (unsigned long)thread_id, method, path, stage, elapsed);
}

char* get_current_date() {
    static char date_buf[128];
    time_t now = time(0);
    struct tm *gmt = gmtime(&now);
    strftime(date_buf, sizeof(date_buf), "%a, %d %b %Y %H:%M:%S GMT", gmt);
    return date_buf;
}

http_response_t* create_http_response(int status_code, const char* status_text, 
                                      const char* content_type, const char* body) {
    http_response_t *response = malloc(sizeof(http_response_t));
    if (!response) return NULL;

    size_t body_len = body ? strlen(body) : 0;
    size_t response_size = 512 + body_len;

    response->data = malloc(response_size);
    if (!response->data) {
        free(response);
        return NULL;
    }

    response->len = snprintf(response->data, response_size,
                             "HTTP/1.1 %d %s\r\n"
                             "Date: %s\r\n"
                             "Server: libuv-threaded/1.0\r\n"
                             "Content-Type: %s\r\n"
                             "Content-Length: %zu\r\n"
                             "Connection: close\r\n"
                             "\r\n"
                             "%s",
                             status_code, status_text,
                             get_current_date(),
                             content_type,
                             body_len,
                             body ? body : ""
                             );

    return response;
}

void send_response(client_t *client, http_response_t *response) {
    uv_write_t *req = malloc(sizeof(uv_write_t));
    if (!req) {
        fprintf(stderr, "Failed to allocate write request\n");
        free(response->data);
        free(response);
        return;
    }

    req->data = response;
    uv_buf_t buf = uv_buf_init(response->data, response->len);

    int rc = uv_write(req, (uv_stream_t*)client, &buf, 1, on_write);
    if (rc < 0) {
        fprintf(stderr, "uv_write error: %s\n", uv_strerror(rc));
        free(response->data);
        free(response);
        free(req);
    }
}

// This runs in a thread pool thread
void process_request_in_thread(uv_work_t *work_req) {
    work_data_t *work_data = (work_data_t*)work_req->data;
    client_t *client = work_data->client;
    pthread_t thread_id = pthread_self();
    uint64_t elapsed;

    elapsed = get_timestamp_ms() - client->start_time;
    log_request(client->request_id, client->method, client->path, 
                "Started in thread", thread_id, elapsed);

    // Simulate authentication work
    printf("  [THREAD-%lu] Performing authentication...\n", (unsigned long)thread_id);
    usleep(100000); // 100ms
    elapsed = get_timestamp_ms() - client->start_time;
    log_request(client->request_id, client->method, client->path, 
                "Authentication complete", thread_id, elapsed);

    // Simulate database work
    printf("  [THREAD-%lu] Querying database...\n", (unsigned long)thread_id);
    usleep(200000); // 200ms
    elapsed = get_timestamp_ms() - client->start_time;
    log_request(client->request_id, client->method, client->path, 
                "Database query complete", thread_id, elapsed);

    // Simulate business logic
    printf("  [THREAD-%lu] Processing business logic...\n", (unsigned long)thread_id);
    usleep(150000); // 150ms

    // Extra delay for /slow endpoint
    if (strcmp(client->path, "/slow") == 0) {
        printf("  [THREAD-%lu] Slow endpoint - extra processing...\n", (unsigned long)thread_id);
        usleep(1000000); // 1 second extra
    }

    elapsed = get_timestamp_ms() - client->start_time;
    log_request(client->request_id, client->method, client->path, 
                "Processing complete", thread_id, elapsed);
}

// This runs back on the main thread after work is done
void after_work_complete(uv_work_t *work_req, int status) {
    work_data_t *work_data = (work_data_t*)work_req->data;
    client_t *client = work_data->client;
    uint64_t elapsed = get_timestamp_ms() - client->start_time;

    printf("  [MAIN] Work completed, generating response...\n");

    http_response_t *response = NULL;

    if (strcmp(client->method, "GET") == 0) {
        if (strcmp(client->path, "/") == 0) {
            char html[1024];
            snprintf(html, sizeof(html),
                     "<!DOCTYPE html>\n"
                     "<html><head><title>Threaded HTTP Server</title></head>\n"
                     "<body><h1>Request #%d Processed in Thread!</h1>\n"
                     "<p>Processing time: %lums</p>\n"
                     "<p>This was processed in a worker thread.</p>\n"
                     "</body></html>\n",
                     client->request_id, elapsed);
            response = create_http_response(200, "OK", "text/html", html);
        } else if (strncmp(client->path, "/api", 4) == 0) {
            char json[512];
            snprintf(json, sizeof(json),
                     "{\"request_id\":%d,\"processing_time_ms\":%lu,"
                     "\"message\":\"Hello from threaded server!\","
                     "\"thread_processed\":true,\"status\":\"success\"}", 
                     client->request_id, elapsed);
            response = create_http_response(200, "OK", "application/json", json);
        } else if (strcmp(client->path, "/slow") == 0) {
            char html[1024];
            snprintf(html, sizeof(html),
                     "<!DOCTYPE html>\n"
                     "<html><head><title>Slow Endpoint</title></head>\n"
                     "<body><h1>Slow Request #%d Completed</h1>\n"
                     "<p>Total processing time: %lums</p>\n"
                     "<p>This was processed in a background thread, so other requests weren't blocked!</p>\n"
                     "</body></html>\n",
                     client->request_id, elapsed);
            response = create_http_response(200, "OK", "text/html", html);
        } else {
            response = create_http_response(404, "Not Found", "text/html", 
                                            "<!DOCTYPE html><html><body><h1>404 - Not Found</h1></body></html>");
        }
    } else if (strcmp(client->method, "POST") == 0) {
        char json[512];
        snprintf(json, sizeof(json),
                 "{\"request_id\":%d,\"processing_time_ms\":%lu,"
                 "\"message\":\"POST processed in thread\",\"status\":\"success\"}", 
                 client->request_id, elapsed);
        response = create_http_response(200, "OK", "application/json", json);
    } else {
        response = create_http_response(405, "Method Not Allowed", "text/plain", "Method Not Allowed");
    }

    if (response) {
        send_response(client, response);
    }

    elapsed = get_timestamp_ms() - client->start_time;
    log_request(client->request_id, client->method, client->path, 
                "Response sent - COMPLETED", 0, elapsed);

    // Close connection
    uv_close((uv_handle_t*)client, on_close);

    // Cleanup
    free(work_data);
    printf("\n");
}

void handle_request(client_t *client) {
    /*pthread_mutex_lock(&counter_mutex);*/
    client->request_id = ++request_counter;
    /*pthread_mutex_unlock(&counter_mutex);*/

    client->start_time = get_timestamp_ms();

    printf("\n=== THREADED REQUEST PROCESSING ===\n");
    log_request(client->request_id, client->method, client->path, 
                "RECEIVED - queuing for thread pool", 0, 0);

    // Create work request
    work_data_t *work_data = malloc(sizeof(work_data_t));
    if (!work_data) {
        fprintf(stderr, "Failed to allocate work data\n");
        return;
    }

    work_data->client = client;
    work_data->work_req.data = work_data;

    // Queue work to thread pool
    int rc = uv_queue_work(uv_default_loop(), &work_data->work_req, 
                           process_request_in_thread, after_work_complete);
    if (rc < 0) {
        fprintf(stderr, "Failed to queue work: %s\n", uv_strerror(rc));
        free(work_data);
    } else {
        printf("  [MAIN] Request queued to thread pool\n");
    }
}

int parse_request_line(client_t *client, const char *line) {
    return sscanf(line, "%15s %255s %15s", client->method, client->path, client->version) == 3;
}

int find_header_end(const char *buffer, size_t len) {
    for (size_t i = 0; i < len - 3; i++) {
        if (buffer[i] == '\r' && buffer[i+1] == '\n' && 
            buffer[i+2] == '\r' && buffer[i+3] == '\n') {
            return i + 4;
        }
    }
    return -1;
}

int get_content_length(const char *headers) {
    const char *cl_header = strstr(headers, "Content-Length:");
    if (!cl_header) {
        cl_header = strstr(headers, "content-length:");
    }
    if (cl_header) {
        return atoi(cl_header + 15);
    }
    return 0;
}

void process_http_data(client_t *client, const char *data, ssize_t len) {
    if (client->buffer_pos + len >= client->buffer_size) {
        size_t new_size = client->buffer_size * 2;
        while (new_size < client->buffer_pos + len + 1) {
            new_size *= 2;
        }
        char *new_buffer = realloc(client->buffer, new_size);
        if (!new_buffer) {
            fprintf(stderr, "Failed to resize buffer\n");
            uv_close((uv_handle_t*)client, on_close);
            return;
        }
        client->buffer = new_buffer;
        client->buffer_size = new_size;
    }

    memcpy(client->buffer + client->buffer_pos, data, len);
    client->buffer_pos += len;
    client->buffer[client->buffer_pos] = '\0';

    if (!client->headers_complete) {
        int header_end = find_header_end(client->buffer, client->buffer_pos);
        if (header_end > 0) {
            client->headers_complete = 1;

            char *line_end = strstr(client->buffer, "\r\n");
            if (line_end) {
                *line_end = '\0';
                if (!parse_request_line(client, client->buffer)) {
                    fprintf(stderr, "Invalid request line\n");
                    http_response_t *response = create_http_response(400, "Bad Request", "text/plain", "Bad Request");
                    if (response) send_response(client, response);
                    return;
                }
                *line_end = '\r';
            }

            client->content_length = get_content_length(client->buffer);
            client->body_received = client->buffer_pos - header_end;
        }
    }

    if (client->headers_complete && client->body_received >= client->content_length) {
        handle_request(client);
    }
}

void on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf) {
    client_t *client = (client_t*)stream;

    if (nread > 0) {
        process_http_data(client, buf->base, nread);
    } else if (nread < 0) {
        if (nread != UV_EOF) {
            fprintf(stderr, "Read error: %s\n", uv_strerror((int)nread));
        }
        uv_close((uv_handle_t*)stream, on_close);
    }

    if (buf->base) {
        free(buf->base);
    }
}

void on_new_connection(uv_stream_t *server_stream, int status) {
    if (status < 0) {
        fprintf(stderr, "New connection error: %s\n", uv_strerror(status));
        return;
    }

    client_t *client = malloc(sizeof(client_t));
    if (!client) {
        fprintf(stderr, "Failed to allocate memory for client\n");
        return;
    }

    memset(client, 0, sizeof(client_t));
    client->buffer_size = MAX_REQUEST_SIZE;
    client->buffer = malloc(client->buffer_size);
    if (!client->buffer) {
        fprintf(stderr, "Failed to allocate buffer for client\n");
        free(client);
        return;
    }

    int rc = uv_tcp_init(uv_default_loop(), &client->handle);
    if (rc < 0) {
        fprintf(stderr, "uv_tcp_init error: %s\n", uv_strerror(rc));
        free(client->buffer);
        free(client);
        return;
    }

    if (uv_accept(server_stream, (uv_stream_t*)client) == 0) {
        printf("  [MAIN] New client connected\n");
        rc = uv_read_start((uv_stream_t*)client, alloc_buffer, on_read);
        if (rc < 0) {
            fprintf(stderr, "uv_read_start error: %s\n", uv_strerror(rc));
            uv_close((uv_handle_t*)client, on_close);
        }
    } else {
        uv_close((uv_handle_t*)client, on_close);
    }
}

int main() {
    uv_loop_t *loop = uv_default_loop();
    uv_tcp_t server;
    struct sockaddr_in addr;

    int rc = uv_tcp_init(loop, &server);
    if (rc < 0) {
        fprintf(stderr, "uv_tcp_init error: %s\n", uv_strerror(rc));
        return 1;
    }

    rc = uv_ip4_addr("0.0.0.0", SERVER_PORT, &addr);
    if (rc < 0) {
        fprintf(stderr, "uv_ip4_addr error: %s\n", uv_strerror(rc));
        return 1;
    }

    rc = uv_tcp_bind(&server, (const struct sockaddr*)&addr, 0);
    if (rc < 0) {
        fprintf(stderr, "uv_tcp_bind error: %s\n", uv_strerror(rc));
        return 1;
    }

    rc = uv_listen((uv_stream_t*)&server, 128, on_new_connection);
    if (rc < 0) {
        fprintf(stderr, "uv_listen error: %s\n", uv_strerror(rc));
        return 1;
    }

    printf("HTTP/1.1 Server with Thread Pool listening on port %d\n", SERVER_PORT);
    printf("Thread pool size: %d threads\n", THREAD_POOL_SIZE);
    printf("=== REAL THREADING DEMONSTRATION ===\n");
    printf("Test concurrent requests:\n");
    printf("  curl http://localhost:%d/ & curl http://localhost:%d/api & curl http://localhost:%d/slow &\n", 
           SERVER_PORT, SERVER_PORT, SERVER_PORT);
    printf("=====================================\n\n");

    return uv_run(loop, UV_RUN_DEFAULT);
}
