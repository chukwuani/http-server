#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <zlib.h>

#define PORT 4221
#define BUFFER 1024
#define COMPRESSION_SCHEME "gzip"

typedef struct
{
	char method[BUFFER];
	char url[BUFFER];
	char accept_encoding[BUFFER];
	char user_agent[BUFFER];
	int closed;
} request_t;

void trim_trailing_comma(char *str)
{
	size_t len = strlen(str);
	while (len > 0 && str[len - 1] == ',')
	{
		str[len - 1] = '\0';
		len--;
	}
}

void parse_request(const char *request_str, request_t *request)
{
	// Parses the raw HTTP request string into a structured request_t.
	// This is a simplified parser that only extracts the method, URL,
	// Accept-Encoding header, User-Agent header, and Connection close header.

	char temp[BUFFER];
	int j = 0;
	int i = 0;

	while (request_str[i] != '\n' && i < BUFFER - 1)
	{
		if (request_str[i] == ' ' || request_str[i] == '\r')
		{
			temp[j] = '\0';
			if (j > 0)
			{
				if (strlen(request->method) == 0)
				{
					strcpy(request->method, temp);
				}
				else if (strlen(request->url) == 0)
				{
					strcpy(request->url, temp);
				}
			}
			j = 0;
		}
		else
		{
			if (j < BUFFER - 1)
			{
				temp[j] = request_str[i];
				j++;
			}
		}

		i++;
	}

	request->method[BUFFER - 1] = '\0';
	request->url[BUFFER - 1] = '\0';

	const char *ae_header = "Accept-Encoding:";
	const char *ua_header = "User-Agent:";
	const char *close_header = "Connection: close";
	request->closed = 0;

	const char *found_ae = strstr(request_str, ae_header);
	// printf("Found Accept-Encoding header: %s\n", found_ae);

	if (found_ae)
	{
		found_ae += strlen(ae_header);
		while (*found_ae == ' ')
			found_ae++;

		int k = 0;
		while (found_ae[k] != '\r' && found_ae[k] != '\n' && found_ae[k] != '\0' && k < BUFFER - 1)
		{
			request->accept_encoding[k] = found_ae[k];
			k++;
		}
		request->accept_encoding[k] = '\0';
	}

	const char *found_ua = strstr(request_str, ua_header);
	// printf("Found User-Agent header: %s\n", found_ua);

	if (found_ua)
	{
		found_ua += strlen(ua_header);
		while (*found_ua == ' ')
			found_ua++;

		int k = 0;
		while (found_ua[k] != '\r' && found_ua[k] != '\n' && found_ua[k] != '\0' && k < BUFFER - 1)
		{
			request->user_agent[k] = found_ua[k];
			k++;
		}
		request->user_agent[k] = '\0';
	}

	const char *found_close = strstr(request_str, close_header);
	if (found_close)
	{
		request->closed = 1;
	}
}

int gzip_compress(const unsigned char *src, size_t src_len, unsigned char *dest, size_t *dest_len)
{
	// Compresses src into dest using gzip framing (RFC 1952) via zlib's deflate.
	// *dest_len must hold the capacity of dest on entry; on success it is
	// updated to the number of compressed bytes written. Returns 0 on success,
	// -1 on failure.

	z_stream strm;
	memset(&strm, 0, sizeof(strm));

	// windowBits = 15 + 16 tells zlib to wrap the deflate stream in a gzip
	// header/trailer (RFC 1952) instead of the default zlib (RFC 1950) one.
	if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK)
	{
		return -1;
	}

	strm.next_in = (unsigned char *)src;
	strm.avail_in = (unsigned int)src_len;
	strm.next_out = dest;
	strm.avail_out = (unsigned int)*dest_len;

	int ret = deflate(&strm, Z_FINISH);
	if (ret != Z_STREAM_END)
	{
		deflateEnd(&strm);
		return -1;
	}

	*dest_len = strm.total_out;
	deflateEnd(&strm);
	return 0;
}

int client_connection(int server_fd)
{
	struct sockaddr_in client_addr;
	socklen_t client_addr_len = sizeof(client_addr);
	int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);

	return client_fd;
}

int server_setup()
{
	int server_fd;
	struct sockaddr_in server_addr = {
		.sin_family = AF_INET,
		.sin_port = htons(PORT),
		.sin_addr = {htonl(INADDR_ANY)},
	};

	server_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (server_fd == -1)
	{
		printf("Socket creation failed: %s...\n", strerror(errno));
		return -1;
	}

	int reuse = 1;
	if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
	{
		printf("SO_REUSEADDR failed: %s \n", strerror(errno));
		close(server_fd);
		return -1;
	}

	if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) != 0)
	{
		printf("Bind failed: %s \n", strerror(errno));
		close(server_fd);
		return -1;
	}

	int connection_backlog = 5;
	if (listen(server_fd, connection_backlog) != 0)
	{
		printf("Listen failed: %s \n", strerror(errno));
		close(server_fd);
		return -1;
	}

	return server_fd;
}

int main()
{
	setbuf(stdout, NULL);
	setbuf(stderr, NULL);

	printf("Logs from your program will appear here!\n");

	pid_t child_pid;
	int client_fd;
	int server_fd = server_setup();

	if (server_fd == -1)
		return 1;

	printf("Waiting for a client to connect...\n");

	while (1)
	{
		client_fd = client_connection(server_fd);
		if (client_fd == -1)
		{
			printf("Accept failed: %s\n", strerror(errno));
			continue;
		}

		printf("Client connected\n");

		if ((child_pid = fork()) == 0)
		{
			close(server_fd);

			while (1)
			{
				char read_buffer[BUFFER];

				ssize_t read_status = recv(client_fd, read_buffer, BUFFER - 1, 0);
				if (read_status == -1)
				{
					printf("Receiving data from client failed: %s \n", strerror(errno));
					close(client_fd);
					exit(1);
				}

				read_buffer[read_status] = '\0';

				printf("Received request:\n%s\n", read_buffer);

				request_t request = {0};
				parse_request(read_buffer, &request);

				char response[BUFFER * 2] = {0};
				size_t response_len = 0;

				if (strlen(request.method) == 0 || strlen(request.url) == 0)
				{
					strcpy(response, "HTTP/1.1 400 Bad Request\r\n\r\n");
					send(client_fd, response, strlen(response), 0);
					close(client_fd);
					exit(1);
				}

				if (strcmp(request.method, "GET") != 0)
				{
					strcpy(response, "HTTP/1.1 405 Method Not Allowed\r\n\r\n");
				}
				else if (strcmp(request.url, "/") == 0)
				{
					strcpy(response, "HTTP/1.1 200 OK\r\n\r\n");
				}
				else if (strncmp(request.url, "/echo/", 6) == 0)
				{
					char *echo_response = request.url + 6;
					int has_accept_encoding = strlen(request.accept_encoding) > 0;
					int supports_compression = 0;

					if (has_accept_encoding)
					{
						char *ae_token = strtok(request.accept_encoding, " ");

						while (ae_token)
						{
							trim_trailing_comma(ae_token);

							if (strcmp(ae_token, COMPRESSION_SCHEME) == 0)
							{
								supports_compression = 1;
								printf("Client accepts encoding token:%s\n", ae_token);
								break;
							}

							ae_token = strtok(NULL, " ");
						}
					}

					if (supports_compression)
					{
						unsigned char compressed[BUFFER * 2];
						size_t compressed_len = sizeof(compressed);

						if (gzip_compress((unsigned char *)echo_response, strlen(echo_response),
										  compressed, &compressed_len) == 0)
						{
							int header_len = snprintf(response, BUFFER * 2,
													  "HTTP/1.1 200 OK\r\nContent-Encoding: %s\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n",
													  COMPRESSION_SCHEME, compressed_len);

							memcpy(response + header_len, compressed, compressed_len);
							response_len = (size_t)header_len + compressed_len;
						}
						else
						{
							snprintf(response, BUFFER * 2,
									 "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s",
									 strlen(echo_response), echo_response);
						}
					}
					else
					{
						snprintf(response, sizeof(response),
								 "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s",
								 strlen(echo_response), echo_response);
					}
				}
				else if (strcmp(request.url, "/user-agent") == 0)
				{
					int has_user_agent = strlen(request.user_agent) > 0;

					if (has_user_agent)
					{
						snprintf(response, sizeof(response),
								 "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s",
								 strlen(request.user_agent), request.user_agent);
					}
					else
					{
						strcpy(response, "HTTP/1.1 404 Not Found\r\n\r\n");
					}
				}
				else
				{
					strcpy(response, "HTTP/1.1 404 Not Found\r\n\r\n");
				}

				if (request.closed)
				{
					printf("Client requested connection close. Closing connection.\n");
					snprintf(response, sizeof(response),
							 "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 19\r\nConnection: close\r\n\r\n");
				}

				if (response_len == 0)
					response_len = strlen(response);

				send(client_fd, response, response_len, 0);

				if (request.closed)
				{
					close(client_fd);
					exit(0);
				}
			}
		}

		close(client_fd);
	}

	close(server_fd);

	return 0;
}