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
#include <time.h>
#include <unistd.h>

int g_failures = 0;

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

void test_char(void);
void test_uint16(void);
void test_string(void);
void test_mixed(void);
void test_endianness(void);
void test_interleaved_read_write(void);
void test_write(void);
void test_read(void);
void test_rdwr_file(void);
void test_fifo_rejects_regular_file(void);
void test_fifo_rejects_directory(void);
void test_fifo_rejects_nonexistent_parent(void);
void test_fifo_roundtrip(void);
void test_tcp_connect_fail(void);
void test_tcp_pingpong(void);
void test_socket_get_error(void);
void test_poll_guards(void);
void test_poll_single_socket_idle(void);
void test_poll_single_socket_data(void);
void test_poll_single_fifo_timeout(void);
void test_poll_multi_two_fifos(void);
void test_udp_connected_roundtrip(void);
void test_udp_bound_explicit_send_to(void);
void test_udp_send_to_bound_null_host(void);
void test_udp_zero_byte_datagram(void);
void test_udp_out_host_port_populated(void);
void test_udp_readable_bytes_consecutive(void);
void test_udp_guards(void);
void test_null_guards(void);
void test_byte_counts(void);
void test_wrong_type_guards(void);
void test_udp_send_to_connected_dest(void);

static void sleep_ms(int ms)
{
    struct timespec ts = {0, ms * 1000000L};
    nanosleep(&ts, NULL);
}

static bool child_succeeded(pid_t pid)
{
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static void ensure_file(const char* path, const char* content)
{
    FILE* f = fopen(path, "w");
    if(f) {
        fputs(content, f);
        fclose(f);
    }
}

typedef struct {
    const char* name;
    void (*fn)(void);
} TestCase;

static const TestCase tests[] = {
    {"char", test_char},
    {"uint16", test_uint16},
    {"string", test_string},
    {"mixed", test_mixed},
    {"endianness", test_endianness},
    {"interleaved read/write", test_interleaved_read_write},
    {"write file", test_write},
    {"read file", test_read},
    {"rdwr file", test_rdwr_file},
    {"fifo rejects regfile", test_fifo_rejects_regular_file},
    {"fifo rejects dir", test_fifo_rejects_directory},
    {"fifo rejects no parent", test_fifo_rejects_nonexistent_parent},
    {"fifo roundtrip", test_fifo_roundtrip},
    {"tcp connect fail", test_tcp_connect_fail},
    {"tcp pingpong", test_tcp_pingpong},
    {"socket get error", test_socket_get_error},
    {"poll guards", test_poll_guards},
    {"poll single idle", test_poll_single_socket_idle},
    {"poll single data", test_poll_single_socket_data},
    {"poll single fifo", test_poll_single_fifo_timeout},
    {"poll multi fifo", test_poll_multi_two_fifos},
    {"udp connected", test_udp_connected_roundtrip},
    {"udp bound explicit", test_udp_bound_explicit_send_to},
    {"udp bound null host", test_udp_send_to_bound_null_host},
    {"udp zero byte", test_udp_zero_byte_datagram},
    {"udp out host/port", test_udp_out_host_port_populated},
    {"udp readable consecutive", test_udp_readable_bytes_consecutive},
    {"udp guards", test_udp_guards},
    {"udp send_to connected dest", test_udp_send_to_connected_dest},
    {"null guards", test_null_guards},
    {"byte counts", test_byte_counts},
    {"wrong type guards", test_wrong_type_guards},
};

int main(void)
{
    printf("Pesma test skeleton running...\n");

    for(size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) { tests[i].fn(); }

    return g_failures ? 1 : 0;
}

void test_endianness(void)
{
    PHandle* handle = pesma_buffer_create(1024);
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

    pesma_handle_free(handle);
}

void test_rdwr_file(void)
{
    printf("[TESTS] Read/Write mixed test \n\n");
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

void test_read(void)
{

    ensure_file("readme.txt", "0123456789abcdef");

    printf("[TESTS] File test. Read chars from readme.txt, output: characters:");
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

void test_write(void)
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

void test_mixed(void)
{
    PHandle* handle = pesma_buffer_create(1024);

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

    pesma_handle_free(handle);

    return;
}

void test_interleaved_read_write(void)
{
    PHandle* handle = pesma_buffer_create(1024);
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
    pesma_handle_free(handle);
    return;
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

        pesma_write_uint32(h, 0xDEADBEEF);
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
        CHECK_EQ(v, 0xDEADBEEF);
        pesma_handle_free(h);
    }

    CHECK_EQ(child_succeeded(pid), 1);

    remove(fifo_path);
    printf("[TESTS] FIFO roundtrip OK\n\n");
}

void test_string(void)
{
    PHandle* handle = pesma_buffer_create(1024);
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

    pesma_handle_free(handle);

    return;
}

void test_uint16(void)
{
    PHandle* handle = pesma_buffer_create(2014);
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

    pesma_handle_free(handle);

    return;
}

void test_char(void)
{
    PHandle* handle = pesma_buffer_create(1024);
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

    pesma_handle_free(handle);

    return;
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
    sleep_ms(50);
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

    bool child_ok = child_succeeded(pid);
    CHECK_EQ(child_ok, 1);
    if(child_ok)
        printf("[TESTS] TCP ping-pong OK\n\n");
}

void test_socket_get_error(void)
{
    printf("[TESTS] socket_get_error\n");

    /* Non-socket handle => -1 */
    PHandle* buf = pesma_buffer_create(64);
    CHECK_EQ(pesma_socket_get_error(buf), -1);
    pesma_handle_free(buf);

    /* NULL => -1 */
    CHECK_EQ(pesma_socket_get_error(NULL), -1);

    /* Healthy connected socket => 0. Fork: child = server, parent = client. */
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

    sleep_ms(50);

    PHandle* h = pesma_tcp_connect("127.0.0.1", 9091);
    CHECK_EQ(h != NULL, 1);
    if(!h) {
        waitpid(pid, NULL, 0);
        return;
    }

    CHECK_EQ(pesma_socket_get_error(h), 0);

    pesma_handle_free(h);
    CHECK_EQ(child_succeeded(pid), 1);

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
        sleep_ms(50);
        PHandle* h = pesma_tcp_connect("127.0.0.1", 9093);
        if(!h)
            exit(1);
        sleep_ms(500);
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
        /* No data from peer => POLLIN times out */
        CHECK_EQ(pesma_poll_single(client, POLLIN, 100), 0);
        /* Socket is writable => POLLOUT fires immediately */
        short r = pesma_poll_single(client, POLLOUT, 100);
        CHECK_EQ((r & POLLOUT) != 0, 1);
        pesma_handle_free(client);
    }
    pesma_handle_free(serv);

    CHECK_EQ(child_succeeded(pid), 1);

    printf("[TESTS] poll_single on idle socket OK\n\n");
}

void test_poll_single_socket_data(void)
{
    printf("[TESTS] poll_single on socket with data\n");

    pid_t pid = fork();
    if(pid == 0) {
        sleep_ms(50);
        PHandle* h = pesma_tcp_connect("127.0.0.1", 9094);
        if(!h)
            exit(1);
        pesma_write_bytestream(h, "hi", 2);
        pesma_send(h, 2);
        sleep_ms(500);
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

    CHECK_EQ(child_succeeded(pid), 1);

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
        sleep_ms(200);
        pesma_write_uint32(h, 0xDEADBEEF);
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
        CHECK_EQ(v, 0xDEADBEEF);
        pesma_handle_free(h);
    }

    CHECK_EQ(child_succeeded(pid), 1);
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
        sleep_ms(50);

        PHandle* arr[2] = {h1, h2};
        short revents[2] = {0, 0};
        int n = pesma_poll_multi(arr, 2, POLLIN, revents, 1000);
        CHECK_EQ(n, 2);
        CHECK_EQ((revents[0] & POLLIN) != 0, 1);
        CHECK_EQ((revents[1] & POLLIN) != 0, 1);

        pesma_handle_free(h1);
        pesma_handle_free(h2);
    }

    CHECK_EQ(child_succeeded(pid1), 1);
    CHECK_EQ(child_succeeded(pid2), 1);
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
        pesma_handle_free(server);
        PHandle* client = pesma_udp_connect("127.0.0.1", 9100);
        if(!client)
            exit(1);

        pesma_write_uint32(client, 0xDEADBEEF);
        ssize_t sent = pesma_send(client, 4); /* delegates to udp_send_to(NULL, NULL) */
        if(sent != 4) {
            pesma_handle_free(client);
            exit(2);
        }
        pesma_handle_free(client);
        exit(0);
    }

    sleep_ms(100);

    ssize_t n = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n, 4);

    uint32_t v = 0;
    pesma_read_uint32(server, &v);
    CHECK_EQ(v, 0xDEADBEEF);

    pesma_handle_free(server);

    CHECK_EQ(child_succeeded(pid), 1);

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
        pesma_handle_free(server);
        PHandle* client = pesma_udp_connect("127.0.0.1", 9105);
        if(!client)
            exit(1);

        /* empty write buffer => 0-byte datagram */
        ssize_t sent = pesma_send(client, 0);
        if(sent != 0) {
            pesma_handle_free(client);
            exit(2);
        }
        pesma_handle_free(client);
        exit(0);
    }

    sleep_ms(100);

    ssize_t n = pesma_udp_recv_from(server, NULL, NULL, 0);
    CHECK_EQ(n, 0); /* 0 is valid — empty datagram, not EOF */

    pesma_handle_free(server);

    CHECK_EQ(child_succeeded(pid), 1);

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
        pesma_handle_free(server);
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

    sleep_ms(100);

    char out_host[64] = {0};
    uint16_t out_port = 0;
    ssize_t n = pesma_udp_recv_from(server, out_host, &out_port, sizeof(out_host));
    CHECK_EQ(n, 2);

    uint16_t claimed_port = 0;
    pesma_read_uint16(server, &claimed_port);

    CHECK_EQ(strcmp(out_host, "127.0.0.1"), 0);
    CHECK_EQ(out_port, claimed_port); /* sender's local port == kernel-reported src port */

    pesma_handle_free(server);

    CHECK_EQ(child_succeeded(pid), 1);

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
        pesma_handle_free(server);
        PHandle* client = pesma_udp_connect("127.0.0.1", 9106);
        if(!client)
            exit(1);

        pesma_write_uint32(client, 0xAAAAAAAA);
        if(pesma_send(client, 4) != 4) {
            pesma_handle_free(client);
            exit(2);
        }

        sleep_ms(200);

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

    CHECK_EQ(child_succeeded(pid), 1);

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

void test_null_guards(void)
{
    printf("[TESTS] NULL handle guards\n");

    char buf[64];

    /* typed helpers (via internal write/read NULL guards) */
    uint32_t dummy_u32 = 0;
    int8_t dummy_i8 = 0;
    CHECK_EQ(pesma_write_uint32(NULL, 0), -1);
    CHECK_EQ(pesma_write_int8(NULL, 0), -1);
    CHECK_EQ(pesma_read_uint32(NULL, &dummy_u32), -1);
    CHECK_EQ(pesma_read_int8(NULL, &dummy_i8), -1);
    CHECK_EQ(pesma_write_bytestream(NULL, "x", 1), -1);
    CHECK_EQ(pesma_read_bytestream(NULL, buf, 1), -1);

    /* socket creation */
    CHECK_EQ(pesma_tcp_accept(NULL) == NULL, 1);

    /* raw I/O */
    CHECK_EQ(pesma_send(NULL, 0), -1);
    CHECK_EQ(pesma_recv(NULL, 0), -1);

    /* buffer clear */
    CHECK_EQ(pesma_buffer_clear(NULL, 'r'), -1);
    CHECK_EQ(pesma_buffer_clear(NULL, 'w'), -1);

    /* socket options */
    CHECK_EQ(pesma_socket_shutdown(NULL, SHUT_RD), -1);
    CHECK_EQ(pesma_socket_set_reuseaddr(NULL, true), -1);
    CHECK_EQ(pesma_socket_set_nonblock(NULL, true), -1);
    CHECK_EQ(pesma_socket_set_keepalive(NULL, true), -1);
    CHECK_EQ(pesma_socket_set_nodelay(NULL, true), -1);
    CHECK_EQ(pesma_socket_get_error(NULL), -1);
    CHECK_EQ(pesma_socket_get_peer(NULL, buf, sizeof(buf), NULL), -1);
    CHECK_EQ(pesma_socket_get_local(NULL, buf, sizeof(buf), NULL), -1);

    /* file ops */
    CHECK_EQ(pesma_file_size(NULL), -1);
    CHECK_EQ(pesma_file_seek(NULL, 0, SEEK_SET), -1);
    CHECK_EQ(pesma_file_tell(NULL), -1);

    /* byte counts — ssize_t -1 sentinel */
    CHECK_EQ(pesma_readable_bytes(NULL), -1);
    CHECK_EQ(pesma_writeable_bytes(NULL), -1);

    printf("[TESTS] NULL handle guards OK\n\n");
}

void test_byte_counts(void)
{
    printf("[TESTS] readable/writeable bytes\n");

    PHandle* h = pesma_buffer_create(1024);
    CHECK_EQ(h != NULL, 1);

    /* Fresh buffer: nothing readable, capacity is writable */
    CHECK_EQ(pesma_readable_bytes(h), (ssize_t) 0);
    CHECK_EQ(pesma_writeable_bytes(h), (ssize_t) 1024);

    /* After writing 4 bytes */
    pesma_write_uint32(h, 0xDEADBEEF);
    CHECK_EQ(pesma_readable_bytes(h), (ssize_t) 4);
    CHECK_EQ(pesma_writeable_bytes(h), (ssize_t) 1020);

    /* After reading it back */
    uint32_t v = 0;
    pesma_read_uint32(h, &v);
    CHECK_EQ(v, 0xDEADBEEF);
    CHECK_EQ(pesma_readable_bytes(h), (ssize_t) 0);
    CHECK_EQ(pesma_writeable_bytes(h), (ssize_t) 1024);

    /* Buffer clear resets both */
    pesma_write_uint32(h, 0xDEADBEEF);
    pesma_buffer_clear(h, 'r');
    CHECK_EQ(pesma_readable_bytes(h), (ssize_t) 0);
    CHECK_EQ(pesma_writeable_bytes(h), (ssize_t) 1024);

    pesma_handle_free(h);
    printf("[TESTS] readable/writeable bytes OK\n\n");
}

void test_wrong_type_guards(void)
{
    printf("[TESTS] wrong handle type guards\n");

    PHandle* buf = pesma_buffer_create(64);
    char host[64];

    /* Buffer handle to socket options => -1 (type != P_TYPE_SOCKET) */
    CHECK_EQ(pesma_socket_shutdown(buf, SHUT_RD), -1);
    CHECK_EQ(pesma_socket_set_reuseaddr(buf, true), -1);
    CHECK_EQ(pesma_socket_set_nonblock(buf, true), -1);
    CHECK_EQ(pesma_socket_set_keepalive(buf, true), -1);
    CHECK_EQ(pesma_socket_set_nodelay(buf, true), -1);
    CHECK_EQ(pesma_socket_get_error(buf), -1);
    CHECK_EQ(pesma_socket_get_peer(buf, host, sizeof(host), NULL), -1);
    CHECK_EQ(pesma_socket_get_local(buf, host, sizeof(host), NULL), -1);

    /* pesma_tcp_accept on non-server handle => NULL */
    CHECK_EQ(pesma_tcp_accept(buf) == NULL, 1);

    /* udp_send_to / recv_from on non-UDP => -1 (already covered in test_udp_guards,
       but this hits the same guard path from the type side) */

    pesma_handle_free(buf);
    printf("[TESTS] wrong handle type guards OK\n\n");
}

void test_udp_send_to_connected_dest(void)
{
    printf("[TESTS] UDP send_to on connected handle with explicit dest\n");

    PHandle* A = pesma_udp_bind(9110);
    PHandle* B = pesma_udp_bind(9111);
    CHECK_EQ(A != NULL, 1);
    CHECK_EQ(B != NULL, 1);
    if(!A || !B) {
        if(A)
            pesma_handle_free(A);
        if(B)
            pesma_handle_free(B);
        return;
    }

    PHandle* C = pesma_udp_connect("127.0.0.1", 9110);
    CHECK_EQ(C != NULL, 1);
    if(!C) {
        pesma_handle_free(A);
        pesma_handle_free(B);
        return;
    }

    pesma_write_uint32(C, 0xDEADBEEF);
    ssize_t sent = pesma_udp_send_to(C, "127.0.0.1", 9111);
    CHECK_EQ(sent, 4);

    sleep_ms(100);

    /* Connected peer A should NOT have received anything */
    short revA = pesma_poll_single(A, POLLIN, 50);
    CHECK_EQ((revA & POLLIN) != 0, 0);

    /* Explicit dest B should have the datagram */
    short revB = pesma_poll_single(B, POLLIN, 50);
    CHECK_EQ((revB & POLLIN) != 0, 1);

    pesma_udp_recv_from(B, NULL, NULL, 0);
    uint32_t v = 0;
    pesma_read_uint32(B, &v);
    CHECK_EQ(v, 0xDEADBEEF);

    /* Write buffer was cleared after send_to */
    CHECK_EQ(pesma_writeable_bytes(C), (ssize_t) P_SOCKET_BUFFER_SIZE);

    pesma_handle_free(C);
    pesma_handle_free(A);
    pesma_handle_free(B);
    printf("[TESTS] UDP send_to connected dest OK\n\n");
}
