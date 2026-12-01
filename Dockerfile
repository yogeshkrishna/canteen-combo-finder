FROM alpine:3.23 AS build
RUN apk add --no-cache build-base sqlite-dev
WORKDIR /build
COPY src/ ./
RUN cc -std=c17 -O2 -Wall -Wextra -Wpedantic -Werror server.c canteen.c orders.c -lsqlite3 -o /canteen

FROM alpine:3.23
RUN apk add --no-cache sqlite-libs && mkdir -p /var/lib/canteen && chown 65534:65534 /var/lib/canteen
WORKDIR /app
COPY --from=build /canteen ./canteen
COPY web/ ./web/
ENV CANTEEN_BIND_ALL=1 PORT=8765 CANTEEN_ORDERS_DB=/tmp/canteen-orders.sqlite3
USER 65534:65534
EXPOSE 8765
CMD ["./canteen"]
