#include "pesma_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int counter = 0;
int g_failures = 0;

int tests_server();
int tests_read_write(PHandle* handle);
int tests_file();
void test_tcp_connect_fail(void);
void test_tcp_pingpong(void);
void test_socket_get_error(void);

void printString(char* string);
void printChar(unsigned char c);

/* Poll tests */
void test_poll_guards(void);
void test_poll_single_socket_idle(void);
void test_poll_single_socket_data(void);
void test_poll_single_fifo_timeout(void);
void test_poll_multi_two_fifos(void);

/* UDP tests */
void test_udp_connected_roundtrip(void);
void test_udp_bound_explicit_send_to(void);
void test_udp_send_to_bound_null_host(void);
void test_udp_zero_byte_datagram(void);
void test_udp_out_host_port_populated(void);
void test_udp_readable_bytes_consecutive(void);
void test_udp_guards(void);

int main(int argc, char** argv)
{
    // Minimal test skeleton for pesma library
    // TODO: Improve testing kit, this is a jumbled mess

    printf("Pesma test skeleton running...\n");
    PHandle* handle = pesma_buffer_create(1024);
    int i = tests_read_write(handle);
    printf("%d\n", i);
    pesma_handle_free(handle);
    handle = NULL;

    printf("\n");
    i = tests_file();

    test_tcp_connect_fail();

    if(argc > 1 && strcmp(argv[1], "net") == 0)
        tests_server();

    test_tcp_pingpong();

    test_socket_get_error();

    test_poll_guards();
    test_poll_single_socket_idle();
    test_poll_single_socket_data();
    test_poll_single_fifo_timeout();
    test_poll_multi_two_fifos();

    test_udp_connected_roundtrip();
    test_udp_bound_explicit_send_to();
    test_udp_send_to_bound_null_host();
    test_udp_zero_byte_datagram();
    test_udp_out_host_port_populated();
    test_udp_readable_bytes_consecutive();
    test_udp_guards();

    return g_failures ? 1 : 0;
}

void printString(char* string)
{
    int i = 0;
    while(string[i] != '\0') {
        printChar(string[i]);
        i++;
    }
}

void printChar(unsigned char theChar)
{

    switch(theChar) {

    case '\n': printf("\\n\n"); break;
    case '\r': printf("\\r"); break;
    case '\t': printf("\\t"); break;
    default:
        if((theChar < 0x20) || (theChar > 0x7f)) {
            printf("\\%03o", (unsigned char) theChar);
        }
        else {
            printf("%c", theChar);
        }
        break;
    }
}

#define CHECK_EQ(actual, expected)                          \
    do {                                                    \
        if((actual) != (expected)) {                        \
            fprintf(stderr,                                 \
                "[FAIL] %s:%d: %s = 0x%02X, want 0x%02X\n", \
                __FILE__,                                   \
                __LINE__,                                   \
                #actual,                                    \
                (unsigned) (actual),                        \
                (unsigned) (expected));                     \
            g_failures++;                                   \
        }                                                   \
    }                                                       \
    while(0)

void test_endianness(PHandle* handle)
{
    pesma_write_uint32(handle, 0x01020304);

    printf("[TESTS] Endianess test\n\n");

    uint8_t b0, b1, b2, b3;
    pesma_read_uint8(handle, &b0);
    pesma_read_uint8(handle, &b1);
    pesma_read_uint8(handle, &b2);
    pesma_read_uint8(handle, &b3);

    CHECK_EQ(b0, 0x01); /* MSB first */
    CHECK_EQ(b1, 0x02);
    CHECK_EQ(b2, 0x03);
    CHECK_EQ(b3, 0x04); /* LSB last */

    printf("[TESTS] Endianess test concluded\n\n");

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');
}

void test_rdwr_file()
{
    printf("[TESTS] Read/Write mixed test \n\n");
    if(access("rwtest.txt", F_OK) == -1) {
        printf("File not exists, skipping...\n");
        return;
    }
    PHandle* handle = pesma_file_open("rwtest.txt", O_RDWR | O_CREAT, 0644);

    char* str = "Good Luck!";
    char p = '*';
    int8_t i8 = -30;
    uint32_t u32 = 99999;
    uint16_t u16 = 12500;
    int64_t i64 = -1;
    char* str2 = "END";

    printf("[TESTS] Mixed test.  inputs in order: ");
    printf("string %s, ", str);
    printf("char %c, ", p);
    printf("int8 %d, ", i8);
    printf("uint32 %u, ", u32);
    printf("uint16 %u, ", u16);
    printf("int64 %ld, ", i64);
    printf("string %s\n", str2);

    pesma_write_bytestream(handle, str, strlen(str));
    pesma_write_char(handle, p);
    pesma_write_int8(handle, i8);
    pesma_write_uint32(handle, u32);
    pesma_write_uint16(handle, u16);
    pesma_write_int64(handle, i64);
    pesma_write_bytestream(handle, str2, strlen(str2));

    int bytecount = pesma_internal_get_wbuff(handle)->used;

    pesma_send(handle, bytecount);
    pesma_file_seek(handle, 0, SEEK_SET);

    printf("[TESTS] Mixed test. outputs in order:");

    pesma_recv(handle, bytecount);

    char buf[1024];
    pesma_read_bytestream(handle, buf, strlen(str));
    buf[strlen(str)] = '\0';
    printf(" string %s,", buf);
    char c;
    pesma_read_char(handle, &c);
    printf(" char %c,", c);
    int8_t a;
    pesma_read_int8(handle, &a);
    printf(" int8 %d,", a);
    uint32_t b;
    pesma_read_uint32(handle, &b);
    printf(" uint32 %u,", b);
    uint16_t d;
    pesma_read_uint16(handle, &d);
    printf(" uint16 %u,", d);
    int64_t e;
    pesma_read_int64(handle, &e);
    printf(" int64 %ld,", e);

    pesma_read_bytestream(handle, buf, strlen(str2));
    buf[strlen(str2)] = '\0';
    printf(" string %s\n", buf);

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');

    pesma_handle_free(handle);

    printf("[TESTS] Read/Write mixed test done \n\n");

    return;
}

void test_read()
{

    printf("[TESTS] File test. Read chars from readme.txt, output: characters:");
    if(access("readme.txt", F_OK) == -1) {
        printf("File not exists, skipping...\n");
        return;
    }
    PHandle* handle = pesma_file_open("readme.txt", O_RDONLY, 0);
    pesma_recv(handle, 10);

    for(int i = 0; i < 10; i++) {
        char c;
        pesma_read_char(handle, &c);
        printf("%c", c);
    }
    printf("\n");

    pesma_handle_free(handle);

    return;
}

void test_write()
{
    printf("[TESTS] File test. Write data to writeme.txt, output: characters:");

    PHandle* handle = pesma_file_open("writeme.txt", O_RDWR | O_CREAT, 0644);
    pesma_write_bytestream(handle, "characters", strlen("characters"));
    pesma_send(handle, 5);
    pesma_send(handle, 5);
    pesma_write_char(handle, '\n');
    pesma_write_uint64(handle, 99999999);
    pesma_write_int64(handle, -99999999);
    pesma_send(handle, 17);

    pesma_handle_free(handle);

    return;
}

void test_mixed(PHandle* handle)
{
    char* str = "Good Luck!";
    char p = '*';
    int8_t i8 = -30;
    uint32_t u32 = 99999;
    uint16_t u16 = 12500;
    int64_t i64 = -1;
    char* str2 = "END";

    printf("[TESTS] Mixed test. in order: ");
    printf("string %s, ", str);
    printf("char %c, ", p);
    printf("int8 %d, ", i8);
    printf("uint32 %u, ", u32);
    printf("uint16 %u, ", u16);
    printf("int64 %ld, ", i64);
    printf("string %s\n", str2);

    pesma_write_bytestream(handle, str, strlen(str));
    pesma_write_char(handle, p);
    pesma_write_int8(handle, i8);
    pesma_write_uint32(handle, u32);
    pesma_write_uint16(handle, u16);
    pesma_write_int64(handle, i64);
    pesma_write_bytestream(handle, str2, strlen(str2));

    printf("\n[TESTS] Mixed test. outputs in order:");


    char buf[1024];
    pesma_read_bytestream(handle, buf, strlen(str));
    buf[strlen(str)] = '\0';
    printf("%s,", buf);

    char c;
    pesma_read_char(handle, &c);
    printf("%c,", c);
    int8_t a;
    pesma_read_int8(handle, &a);
    printf("%d,", a);
    uint32_t b;
    pesma_read_uint32(handle, &b);
    printf("%u,", b);
    uint16_t d;
    pesma_read_uint16(handle, &d);
    printf("%u,", d);
    int64_t e;
    pesma_read_int64(handle, &e);
    printf("%ld,", e);

    pesma_read_bytestream(handle, buf, strlen(str2));
    buf[strlen(str2)] = '\0';
    printf("%s", buf);

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');

    return;
}

void test_interleaved_read_write(PHandle* handle)
{
    pesma_write_uint32(handle, 0x01020304);
    pesma_write_uint32(handle, 0x05060708);

    uint32_t v1 = 0;
    pesma_read_uint32(handle, &v1);
    CHECK_EQ(v1, 0x01020304);

    pesma_write_uint32(handle, 0x090A0B0C);

    uint32_t v2 = 0, v3 = 0;
    pesma_read_uint32(handle, &v2);
    pesma_read_uint32(handle, &v3);
    CHECK_EQ(v2, 0x05060708);
    CHECK_EQ(v3, 0x090A0B0C);
}

void test_fifo_rejects_directory(void)
{
    printf("[TESTS] FIFO rejects directory\n");

    PHandle* h = pesma_fifo_open("/tmp", O_RDONLY, 0644);
    CHECK_EQ(h == NULL, 1);
    if(h)
        pesma_handle_free(h);

    printf("[TESTS] FIFO rejects directory OK\n\n");
}

void test_fifo_rejects_regular_file(void)
{
    printf("[TESTS] FIFO rejects regular file\n");

    FILE* f = fopen("not_a_fifo.txt", "w");
    if(!f) {
        printf("Cannot create test file\n");
        return;
    }
    fputs("test", f);
    fclose(f);

    PHandle* h = pesma_fifo_open("not_a_fifo.txt", O_RDONLY, 0644);
    CHECK_EQ(h == NULL, 1);
    if(h)
        pesma_handle_free(h);

    remove("not_a_fifo.txt");
    printf("[TESTS] FIFO rejects regular file OK\n\n");
}

void test_fifo_rejects_nonexistent_parent(void)
{
    printf("[TESTS] FIFO rejects nonexistent parent\n");

    PHandle* h = pesma_fifo_open("/nonexistent_dir_xyz/foo", O_RDONLY, 0644);
    CHECK_EQ(h == NULL, 1);
    if(h)
        pesma_handle_free(h);

    printf("[TESTS] FIFO rejects nonexistent parent OK\n\n");
}

void test_fifo_roundtrip(void)
{
    printf("[TESTS] FIFO roundtrip (fork)\n");

    const char* fifo_path = "test.fifo";
    remove(fifo_path); /* clear any leftover from a previous run */

    pid_t pid = fork();
    if(pid == 0) {
        /* Child: writer */
        PHandle* h = pesma_fifo_open(fifo_path, O_WRONLY, 0666);
        if(!h)
            exit(1);

        pesma_write_uint32(h, 0xCAFEBABE);
        if(pesma_send(h, 4) != 4) {
            pesma_handle_free(h);
            exit(2);
        }
        pesma_handle_free(h);
        exit(0);
    }

    /* Parent: reader */
    PHandle* h = pesma_fifo_open(fifo_path, O_RDONLY, 0666);
    CHECK_EQ(h != NULL, 1);
    if(h) {
        pesma_recv(h, 4);
        uint32_t v = 0;
        pesma_read_uint32(h, &v);
        CHECK_EQ(v, 0xCAFEBABE);
        pesma_handle_free(h);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    int child_ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    CHECK_EQ(child_ok, 1);

    remove(fifo_path);
    printf("[TESTS] FIFO roundtrip OK\n\n");
}

void test_string(PHandle* handle)
{
    char* s1 = "Hello World!\n";
    char* s2 = "Test Test 123 123\n";
    char* s3 = "This is a C library\n";

    printf("[TESTS] String testing, string input order: %s,%s,%s\n", s1, s2, s3);

    pesma_write_bytestream(handle, s1, strlen(s1));
    pesma_write_bytestream(handle, s2, strlen(s2));
    pesma_write_bytestream(handle, s3, strlen(s3));

    printf("[TESTS] string testing, tring output order: ");

    char buf[1028];

    pesma_read_bytestream(handle, buf, strlen(s1));
    buf[strlen(s1)] = '\0';
    printf("%s", buf);
    memset(buf, 0, 1028);
    pesma_read_bytestream(handle, buf, strlen(s2));
    buf[strlen(s2)] = '\0';
    printf("%s", buf);
    memset(buf, 0, 1028);
    pesma_read_bytestream(handle, buf, strlen(s3));
    buf[strlen(s3)] = '\0';
    printf("%s\n", buf);
    memset(buf, 0, 1028);

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');

    return;
}

void test_uint16(PHandle* handle)
{
    printf("[TESTS] Uint16 testing, uint16 input order: 203,17,58\n");

    pesma_write_uint16(handle, 203);
    pesma_write_uint16(handle, 17);
    pesma_write_uint16(handle, 58);

    printf("[TESTS] Uint16 testing, uint16 output order: ");


    uint16_t c;
    pesma_read_uint16(handle, &c);
    printf("%d\n", c);
    uint16_t b;
    pesma_read_uint16(handle, &b);
    printf("%d\n", b);
    uint16_t a;
    pesma_read_uint16(handle, &a);
    printf("%d\n", a);

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');

    return;
}

void test_char(PHandle* handle)
{
    printf("[TESTS] Char testing, chars input order: c,b,a\n");

    pesma_write_char(handle, 'c');
    pesma_write_char(handle, 'b');
    pesma_write_char(handle, 'a');

    printf("[TESTS] Char testing, chars output order: ");

    char c;
    pesma_read_char(handle, &c);
    printf("%c,", c);
    char b;
    pesma_read_char(handle, &b);
    printf("%c,", b);
    char a;
    pesma_read_char(handle, &a);
    printf("%c\n", a);

    pesma_buffer_clear(handle, 'w');
    pesma_buffer_clear(handle, 'r');

    return;
}

int tests_read_write(PHandle* handle)
{
    test_char(handle);
    test_uint16(handle);
    test_string(handle);
    test_mixed(handle);
    test_endianness(handle);
    test_interleaved_read_write(handle);
    return 0;
}

int tests_file()
{
    test_write();
    test_read();
    test_rdwr_file();
    test_fifo_rejects_regular_file();
    test_fifo_rejects_directory();
    test_fifo_rejects_nonexistent_parent();
    test_fifo_roundtrip();
    return 0;
}

int tests_server(void)
{
    PHandle* serv = pesma_tcp_listen(8080);
    if(!serv)
        return 1;

    printf("[TESTS] Server listening on :8080 — open http://localhost:8080\n");

    PHandle* client = pesma_tcp_accept(serv);
    if(!client) {
        pesma_handle_free(serv);
        return 1;
    }

    pesma_recv(client, pesma_internal_get_rbuff(client)->size);

    char* buffer = malloc(pesma_internal_get_rbuff(client)->used + 1);
    memset(buffer, 0, pesma_internal_get_rbuff(client)->used + 1);
    memcpy(buffer, pesma_internal_get_rbuff(client)->data, pesma_internal_get_rbuff(client)->used);
    printString(buffer);
    printf("\n");
    free(buffer);

    char resp[] =
        "HTTP/1.0 200 OK\r\nServer: pesma-c\r\nContent-type: " "text/html\r\n\r\n<html>hello, " "wo"
                                                                                                "rl"
                                                                                                "d<"
                                                                                                "/h"
                                                                                                "tm"
                                                                                                "l>"
                                                                                                "\r"
                                                                                                "\n";

    pesma_write_bytestream(client, resp, sizeof(resp) - 1);
    pesma_send(client, pesma_internal_get_wbuff(client)->used);

    pesma_handle_free(client);
    pesma_handle_free(serv);
    return 0;
}

void test_tcp_connect_fail(void)
{
    printf("[TESTS] TCP connect to closed port (expect NULL)\n");
    PHandle* h = pesma_tcp_connect("127.0.0.1", 1);
    CHECK_EQ(h == NULL, 1);
    if(h)
        pesma_handle_free(h); /* defensive: fail if connect unexpectedly succeeded */
    printf("[TESTS] TCP connect fail path OK\n\n");
}

#include <sys/wait.h>
#include <time.h>

void test_tcp_pingpong(void)
{
    printf("[TESTS] TCP ping-pong (fork)\n");

    pid_t pid = fork();
    if(pid == 0) {
        /* child = server */
        PHandle* serv = pesma_tcp_listen(9090);
        if(!serv)
            exit(1);
        PHandle* c = pesma_tcp_accept(serv);
        if(!c) {
            pesma_handle_free(serv);
            exit(1);
        }

        /* receive "ping" */
        pesma_recv(c, 64);
        char buf[16] = {0};
        pesma_read_bytestream(c, buf, 4);
        if(strncmp(buf, "ping", 4) != 0) {
            pesma_handle_free(c);
            pesma_handle_free(serv);
            exit(1);
        }

        /* send "pong" back */
        pesma_write_bytestream(c, "pong", 4);
        pesma_send(c, 4);

        pesma_handle_free(c);
        pesma_handle_free(serv);
        exit(0);
    }

    /* parent = client */
    struct timespec ts = {.tv_sec = 0, .tv_nsec = 50000000};
    nanosleep(&ts, NULL); /* let the listener bind */
    PHandle* h = pesma_tcp_connect("127.0.0.1", 9090);
    CHECK_EQ(h != NULL, 1);
    if(!h) {
        waitpid(pid, NULL, 0);
        return;
    }

    pesma_write_bytestream(h, "ping", 4);
    pesma_send(h, 4);

    pesma_recv(h, 64);
    char buf[16] = {0};
    pesma_read_bytestream(h, buf, 4);
    CHECK_EQ(strncmp(buf, "pong", 4) == 0, 1);

    pesma_handle_free(h);

    int status = 0;
    waitpid(pid, &status, 0);
    int child_ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    CHECK_EQ(child_ok, 1);
    if(child_ok)
        printf("[TESTS] TCP ping-pong OK\n\n");
}

void test_socket_get_error(void)
{
    printf("[TESTS] socket_get_error\n");

    /* Non-socket handle → -1 */
    //TODO: Write comments to indicate testing for failure
    PHandle* buf = pesma_buffer_create(64);
    CHECK_EQ(pesma_socket_get_error(buf), -1);
    pesma_handle_free(buf);

    /* NULL → -1 */
    //TODO: Write comments to indicate testing for failure
    CHECK_EQ(pesma_socket_get_error(NULL), -1);

    /* Healthy connected socket → 0. Fork: child = server, parent = client. */
    pid_t pid = fork();
    if(pid == 0) {
        PHandle* serv = pesma_tcp_listen(9091);
        if(!serv)
            exit(1);
        PHandle* c = pesma_tcp_accept(serv);
        if(!c) {
            pesma_handle_free(serv);
            exit(1);
        }
        int child_err = pesma_socket_get_error(c);
        pesma_handle_free(c);
        pesma_handle_free(serv);
        exit(child_err == 0 ? 0 : 1);
    }

    struct timespec ts = {.tv_sec = 0, .tv_nsec = 50000000};
    nanosleep(&ts, NULL);

    PHandle* h = pesma_tcp_connect("127.0.0.1", 9091);
    CHECK_EQ(h != NULL, 1);
    if(!h) {
        waitpid(pid, NULL, 0);
        return;
    }

    CHECK_EQ(pesma_socket_get_error(h), 0);

    pesma_handle_free(h);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);

    printf("[TESTS] socket_get_error OK\n\n");
}

void test_poll_guards(void)
{
    printf("[TESTS] poll guards\n");

    short revents = 0;
    PHandle* buf = pesma_buffer_create(64);
    PHandle* arr[1] = {buf};
    PHandle* null_arr[1] = {NULL};

    CHECK_EQ(pesma_poll_single(NULL, POLLIN, 100), -1);
    CHECK_EQ(pesma_poll_multi(NULL, 1, POLLIN, &revents, 100), -1);
    CHECK_EQ(pesma_poll_multi(arr, 1, POLLIN, NULL, 100), -1);
    CHECK_EQ(pesma_poll_multi(arr, 0, POLLIN, &revents, 100), -1);
    CHECK_EQ(pesma_poll_multi(arr, 1, POLLIN, &revents, 100), -1); /* buffer not fd-backed */
    CHECK_EQ(pesma_poll_multi(null_arr, 1, POLLIN, &revents, 100), -1);

    pesma_handle_free(buf);
    printf("[TESTS] poll guards OK\n\n");
}

void test_poll_single_socket_idle(void)
{
    printf("[TESTS] poll_single on idle socket\n");

    pid_t pid = fork();
    if(pid == 0) {
        struct timespec ts = {0, 50000000};
        nanosleep(&ts, NULL);
        PHandle* h = pesma_tcp_connect("127.0.0.1", 9093);
        if(!h)
            exit(1);
        struct timespec ts2 = {0, 500000000};
        nanosleep(&ts2, NULL);
        pesma_handle_free(h);
        exit(0);
    }

    PHandle* serv = pesma_tcp_listen(9093);
    CHECK_EQ(serv != NULL, 1);
    if(!serv) {
        waitpid(pid, NULL, 0);
        return;
    }

    PHandle* client = pesma_tcp_accept(serv);
    CHECK_EQ(client != NULL, 1);
    if(client) {
        /* No data from peer → POLLIN times out */
        CHECK_EQ(pesma_poll_single(client, POLLIN, 100), 0);
        /* Socket is writable → POLLOUT fires immediately */
        short r = pesma_poll_single(client, POLLOUT, 100);
        CHECK_EQ((r & POLLOUT) != 0, 1);
        pesma_handle_free(client);
    }
    pesma_handle_free(serv);
    waitpid(pid, NULL, 0);
    printf("[TESTS] poll_single on idle socket OK\n\n");
}

void test_poll_single_socket_data(void)
{
    printf("[TESTS] poll_single on socket with data\n");

    pid_t pid = fork();
    if(pid == 0) {
        struct timespec ts = {0, 50000000};
        nanosleep(&ts, NULL);
        PHandle* h = pesma_tcp_connect("127.0.0.1", 9094);
        if(!h)
            exit(1);
        pesma_write_bytestream(h, "hi", 2);
        pesma_send(h, 2);
        struct timespec ts2 = {0, 500000000};
        nanosleep(&ts2, NULL);
        pesma_handle_free(h);
        exit(0);
    }

    PHandle* serv = pesma_tcp_listen(9094);
    CHECK_EQ(serv != NULL, 1);
    if(!serv) {
        waitpid(pid, NULL, 0);
        return;
    }

    PHandle* client = pesma_tcp_accept(serv);
    CHECK_EQ(client != NULL, 1);
    if(client) {
        short r = pesma_poll_single(client, POLLIN, 500);
        CHECK_EQ((r & POLLIN) != 0, 1);

        pesma_recv(client, 16);
        char buf[16] = {0};
        pesma_read_bytestream(client, buf, 2);
        CHECK_EQ(buf[0], 'h');
        CHECK_EQ(buf[1], 'i');
        pesma_handle_free(client);
    }
    pesma_handle_free(serv);
    waitpid(pid, NULL, 0);
    printf("[TESTS] poll_single on socket with data OK\n\n");
}

void test_poll_single_fifo_timeout(void)
{
    printf("[TESTS] poll_single on FIFO (timeout then data)\n");

    const char* fifo_path = "test_poll.fifo";
    remove(fifo_path);

    pid_t pid = fork();
    if(pid == 0) {
        PHandle* h = pesma_fifo_open(fifo_path, O_WRONLY, 0666);
        if(!h)
            exit(1);
        struct timespec ts = {0, 300000000};
        nanosleep(&ts, NULL);
        pesma_write_uint32(h, 0xCAFEBABE);
        pesma_send(h, 4);
        pesma_handle_free(h);
        exit(0);
    }

    PHandle* h = pesma_fifo_open(fifo_path, O_RDONLY, 0666);
    CHECK_EQ(h != NULL, 1);
    if(h) {
        CHECK_EQ(pesma_poll_single(h, POLLIN, 50), 0);
        short r = pesma_poll_single(h, POLLIN, 500);
        CHECK_EQ((r & POLLIN) != 0, 1);

        pesma_recv(h, 4);
        uint32_t v = 0;
        pesma_read_uint32(h, &v);
        CHECK_EQ(v, 0xCAFEBABE);
        pesma_handle_free(h);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);
    remove(fifo_path);
    printf("[TESTS] poll_single on FIFO OK\n\n");
}

void test_poll_multi_two_fifos(void)
{
    printf("[TESTS] poll_multi (2 FIFOs, both ready)\n");

    const char* fifo1 = "test_poll_a.fifo";
    const char* fifo2 = "test_poll_b.fifo";
    remove(fifo1);
    remove(fifo2);

    pid_t pid1 = fork();
    if(pid1 == 0) {
        PHandle* h = pesma_fifo_open(fifo1, O_WRONLY, 0666);
        if(!h)
            exit(1);
        pesma_write_uint32(h, 0xAAAAAAAA);
        pesma_send(h, 4);
        pesma_handle_free(h);
        exit(0);
    }
    pid_t pid2 = fork();
    if(pid2 == 0) {
        PHandle* h = pesma_fifo_open(fifo2, O_WRONLY, 0666);
        if(!h)
            exit(1);
        pesma_write_uint32(h, 0xBBBBBBBB);
        pesma_send(h, 4);
        pesma_handle_free(h);
        exit(0);
    }

    PHandle* h1 = pesma_fifo_open(fifo1, O_RDONLY, 0666);
    PHandle* h2 = pesma_fifo_open(fifo2, O_RDONLY, 0666);
    CHECK_EQ(h1 != NULL, 1);
    CHECK_EQ(h2 != NULL, 1);

    if(h1 && h2) {
        struct timespec ts = {0, 100000000};
        nanosleep(&ts, NULL);

        PHandle* arr[2] = {h1, h2};
        short revents[2] = {0, 0};
        int n = pesma_poll_multi(arr, 2, POLLIN, revents, 1000);
        CHECK_EQ(n, 2);
        CHECK_EQ((revents[0] & POLLIN) != 0, 1);
        CHECK_EQ((revents[1] & POLLIN) != 0, 1);

        pesma_handle_free(h1);
        pesma_handle_free(h2);
    }

    waitpid(pid1, NULL, 0);
    waitpid(pid2, NULL, 0);
    remove(fifo1);
    remove(fifo2);
    printf("[TESTS] poll_multi (2 FIFOs, both ready) OK\n\n");
}

void test_udp_connected_roundtrip(void)
{
    printf("[TESTS] UDP connected roundtrip\n");

    PHandle* server = pesma_udp_bind(9100);
    CHECK_EQ(server != NULL, 1);
    if(!server)
        return;

    pid_t pid = fork();
    if(pid == 0) {
        PHandle* client = pesma_udp_connect("127.0.0.1", 9100);
        if(!client)
            exit(1);

        pesma_write_uint32(client, 0xCAFEBABE);
        ssize_t sent = pesma_send(client, 4); /* delegates to udp_send_to(NULL, NULL) */
        if(sent != 4) {
            pesma_handle_free(client);
            exit(2);
        }
        pesma_handle_free(client);
        exit(0);
    }

    struct timespec ts = {0, 100000000};
    nanosleep(&ts, NULL);

    ssize_t n = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n, 4);

    uint32_t v = 0;
    pesma_read_uint32(server, &v);
    CHECK_EQ(v, 0xCAFEBABE);

    pesma_handle_free(server);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);
    printf("[TESTS] UDP connected roundtrip OK\n\n");
}

void test_udp_bound_explicit_send_to(void)
{
    printf("[TESTS] UDP bound-to-bound explicit send_to\n");

    PHandle* a = pesma_udp_bind(9101);
    PHandle* b = pesma_udp_bind(9102);
    CHECK_EQ(a != NULL, 1);
    CHECK_EQ(b != NULL, 1);

    if(a && b) {
        pesma_write_uint32(a, 0x11223344);
        ssize_t sent = pesma_udp_send_to(a, "127.0.0.1", 9102);
        CHECK_EQ(sent, 4);

        ssize_t n = pesma_udp_recv_from(b, NULL, NULL, 0);
        CHECK_EQ(n, 4);

        uint32_t v = 0;
        pesma_read_uint32(b, &v);
        CHECK_EQ(v, 0x11223344);
    }

    pesma_handle_free(a);
    pesma_handle_free(b);
    printf("[TESTS] UDP bound-to-bound explicit send_to OK\n\n");
}

void test_udp_send_to_bound_null_host(void)
{
    printf("[TESTS] UDP send_to bound handle with NULL host\n");

    PHandle* bound = pesma_udp_bind(9104);
    CHECK_EQ(bound != NULL, 1);
    if(bound) {
        pesma_write_uint32(bound, 0xDEADBEEF);
        CHECK_EQ(pesma_udp_send_to(bound, NULL, 0), -1);
        pesma_handle_free(bound);
    }

    printf("[TESTS] UDP send_to bound handle with NULL host OK\n\n");
}

void test_udp_zero_byte_datagram(void)
{
    printf("[TESTS] UDP zero-byte datagram\n");

    PHandle* server = pesma_udp_bind(9105);
    CHECK_EQ(server != NULL, 1);
    if(!server)
        return;

    pid_t pid = fork();
    if(pid == 0) {
        PHandle* client = pesma_udp_connect("127.0.0.1", 9105);
        if(!client)
            exit(1);

        /* empty write buffer → 0-byte datagram */
        ssize_t sent = pesma_send(client, 0);
        if(sent != 0) {
            pesma_handle_free(client);
            exit(2);
        }
        pesma_handle_free(client);
        exit(0);
    }

    struct timespec ts = {0, 100000000};
    nanosleep(&ts, NULL);

    ssize_t n = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n, 0); /* 0 is valid — empty datagram, not EOF */

    pesma_handle_free(server);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);
    printf("[TESTS] UDP zero-byte datagram OK\n\n");
}

void test_udp_out_host_port_populated(void)
{
    printf("[TESTS] UDP out_host / out_port populated\n");

    PHandle* server = pesma_udp_bind(9107);
    CHECK_EQ(server != NULL, 1);
    if(!server)
        return;

    pid_t pid = fork();
    if(pid == 0) {
        PHandle* client = pesma_udp_connect("127.0.0.1", 9107);
        if(!client)
            exit(1);

        /* send our own local port so parent can compare */
        char local_host[64] = {0};
        uint16_t local_port = 0;
        pesma_socket_get_local(client, local_host, sizeof(local_host), &local_port);

        pesma_write_uint16(client, local_port);
        pesma_send(client, 2);
        pesma_handle_free(client);
        exit(0);
    }

    struct timespec ts = {0, 100000000};
    nanosleep(&ts, NULL);

    char out_host[64] = {0};
    uint16_t out_port = 0;
    ssize_t n = pesma_udp_recv_from(server, out_host, &out_port, sizeof(out_host));
    CHECK_EQ(n, 2);

    uint16_t claimed_port = 0;
    pesma_read_uint16(server, &claimed_port);

    CHECK_EQ(strcmp(out_host, "127.0.0.1"), 0);
    CHECK_EQ(out_port, claimed_port); /* sender's local port == kernel-reported src port */

    pesma_handle_free(server);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);
    printf("[TESTS] UDP out_host / out_port populated OK\n\n");
}

void test_udp_readable_bytes_consecutive(void)
{
    printf("[TESTS] UDP readable_bytes + consecutive datagrams\n");

    PHandle* server = pesma_udp_bind(9106);
    CHECK_EQ(server != NULL, 1);
    if(!server)
        return;

    pid_t pid = fork();
    if(pid == 0) {
        PHandle* client = pesma_udp_connect("127.0.0.1", 9106);
        if(!client)
            exit(1);

        pesma_write_uint32(client, 0xAAAAAAAA);
        if(pesma_send(client, 4) != 4) {
            pesma_handle_free(client);
            exit(2);
        }

        struct timespec ts = {0, 200000000};
        nanosleep(&ts, NULL);

        pesma_write_uint16(client, 0xBBBB);
        if(pesma_send(client, 2) != 2) {
            pesma_handle_free(client);
            exit(3);
        }

        pesma_handle_free(client);
        exit(0);
    }

    /* First recv_from blocks until A arrives */
    ssize_t n1 = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n1, 4);
    CHECK_EQ(pesma_readable_bytes(server), (size_t) 4);

    uint32_t v1 = 0;
    pesma_read_uint32(server, &v1);
    CHECK_EQ(v1, 0xAAAAAAAA);

    /* Second recv_from blocks until B arrives; readable == 2 (cleared, not 6) */
    ssize_t n2 = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n2, 2);
    CHECK_EQ(pesma_readable_bytes(server), (size_t) 2);

    uint16_t v2 = 0;
    pesma_read_uint16(server, &v2);
    CHECK_EQ(v2, 0xBBBB);

    pesma_handle_free(server);
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK_EQ(WIFEXITED(status) && WEXITSTATUS(status) == 0, 1);
    printf("[TESTS] UDP readable_bytes + consecutive datagrams OK\n\n");
}

void test_udp_guards(void)
{
    printf("[TESTS] UDP guards\n");

    /* NULL handle */
    CHECK_EQ(pesma_udp_send_to(NULL, "127.0.0.1", 9100), -1);
    CHECK_EQ(pesma_udp_recv_from(NULL, NULL, NULL, 0), -1);

    /* non-socket handle (buffer) */
    PHandle* buf = pesma_buffer_create(64);
    CHECK_EQ(pesma_udp_send_to(buf, "127.0.0.1", 9100), -1);
    CHECK_EQ(pesma_udp_recv_from(buf, NULL, NULL, 0), -1);
    pesma_handle_free(buf);

    /* TCP socket handle to UDP functions */
    PHandle* tcp = pesma_tcp_listen(9103);
    CHECK_EQ(tcp != NULL, 1);
    if(tcp) {
        CHECK_EQ(pesma_udp_send_to(tcp, "127.0.0.1", 9100), -1);
        CHECK_EQ(pesma_udp_recv_from(tcp, NULL, NULL, 0), -1);
        pesma_handle_free(tcp);
    }

    printf("[TESTS] UDP guards OK\n\n");
}
