/*
 * Checks that mailesmtp_ehlo_with_ip(session, 1) sends the local socket address
 * as an address literal, over IPv4 and IPv6 loopback.
 */

#include <libetpan/libetpan.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static int check(int family, const char * host, const char * expected)
{
  struct sockaddr_storage addr;
  socklen_t addr_len;
  int listener;
  int fds[2];
  char line[256];
  ssize_t n;
  pid_t pid;
  mailsmtp * smtp;
  int r;
  uint16_t port;

  memset(&addr, 0, sizeof(addr));
  addr.ss_family = family;
  if (family == AF_INET6) {
    ((struct sockaddr_in6 *) &addr)->sin6_addr = in6addr_loopback;
    addr_len = sizeof(struct sockaddr_in6);
  } else {
    ((struct sockaddr_in *) &addr)->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr_len = sizeof(struct sockaddr_in);
  }

  listener = socket(family, SOCK_STREAM, 0);
  if (listener < 0 || bind(listener, (struct sockaddr *) &addr, addr_len) != 0 ||
      listen(listener, 1) != 0 ||
      getsockname(listener, (struct sockaddr *) &addr, &addr_len) != 0) {
    printf("FAIL %s: cannot listen\n", host);
    return 0;
  }
  port = ntohs(family == AF_INET6 ? ((struct sockaddr_in6 *) &addr)->sin6_port
                                  : ((struct sockaddr_in *) &addr)->sin_port);

  if (pipe(fds) != 0)
    return 0;

  pid = fork();
  if (pid == 0) {
    int client = accept(listener, NULL, NULL);
    size_t len = 0;
    const char * greeting = "220 fake ESMTP\r\n";
    const char * ok = "250 fake\r\n";

    write(client, greeting, strlen(greeting));
    while (len < sizeof(line) - 1 && read(client, line + len, 1) == 1 && line[len] != '\n')
      len ++;
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n'))
      len --;
    write(fds[1], line, len);
    write(client, ok, strlen(ok));
    close(client);
    _exit(0);
  }
  close(listener);
  close(fds[1]);

  smtp = mailsmtp_new(0, NULL);
  r = mailsmtp_socket_connect(smtp, host, port);
  if (r == MAILSMTP_NO_ERROR)
    r = mailesmtp_ehlo_with_ip(smtp, 1);
  mailsmtp_free(smtp);

  n = read(fds[0], line, sizeof(line) - 1);
  line[n > 0 ? n : 0] = '\0';
  close(fds[0]);
  waitpid(pid, NULL, 0);

  if (r != MAILSMTP_NO_ERROR || strcmp(line, expected) != 0) {
    printf("FAIL %s: libetpan error %d, server got \"%s\", expected \"%s\"\n", host, r, line, expected);
    return 0;
  }
  printf("PASS %s: server got \"%s\"\n", host, line);
  return 1;
}

int main(void)
{
  int ok = 1;

  signal(SIGPIPE, SIG_IGN);
  ok &= check(AF_INET, "127.0.0.1", "EHLO [127.0.0.1]");
  ok &= check(AF_INET6, "::1", "EHLO [IPv6:::1]");
  return ok ? 0 : 1;
}
