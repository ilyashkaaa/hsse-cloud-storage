package ru.hsse.cloudstorage.server;

import ru.hsse.cloudstorage.handler.HttpRequestHandler;
import io.netty.bootstrap.ServerBootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.MultiThreadIoEventLoopGroup;
import io.netty.channel.nio.NioIoHandler;
import io.netty.channel.socket.SocketChannel;
import io.netty.channel.socket.nio.NioServerSocketChannel;
import io.netty.handler.codec.http.HttpObjectAggregator;
import io.netty.handler.codec.http.HttpServerCodec;
import io.netty.util.concurrent.DefaultEventExecutorGroup;
import io.netty.util.concurrent.EventExecutorGroup;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/** Поднимает HTTP-сервер на Netty. */
public class HttpServer {

    private static final Logger log = LoggerFactory.getLogger(HttpServer.class);

    private static final int MAX_BODY_BYTES = 1024 * 1024;
    private static final int BUSINESS_THREADS = 16;

    private final int port;
    private final HttpRequestHandler requestHandler;

    // boss принимает новые соединения, worker читает и пишет байты.
    private final EventLoopGroup bossGroup = new MultiThreadIoEventLoopGroup(1, NioIoHandler.newFactory());
    private final EventLoopGroup workerGroup = new MultiThreadIoEventLoopGroup(NioIoHandler.newFactory());
    // JDBC блокирует поток, поэтому наш хендлер работает в отдельном пуле,
    // а не в потоках worker (иначе один медленный запрос тормозил бы все соединения).
    private final EventExecutorGroup businessGroup = new DefaultEventExecutorGroup(BUSINESS_THREADS);

    private Channel serverChannel;

    public HttpServer(int port, HttpRequestHandler requestHandler) {
        this.port = port;
        this.requestHandler = requestHandler;
    }

    public void start() throws InterruptedException {
        ServerBootstrap bootstrap = new ServerBootstrap()
                .group(bossGroup, workerGroup)
                .channel(NioServerSocketChannel.class)
                .childHandler(new ChannelInitializer<SocketChannel>() {
                    @Override
                    protected void initChannel(SocketChannel channel) {
                        channel.pipeline()
                                // байты <-> объекты HTTP
                                .addLast(new HttpServerCodec())
                                // склеивает части запроса в один FullHttpRequest
                                .addLast(new HttpObjectAggregator(MAX_BODY_BYTES))
                                .addLast(businessGroup, requestHandler);
                    }
                });
        serverChannel = bootstrap.bind(port).sync().channel();
        log.info("CloudStorageCore слушает порт {}", port);
    }

    public void awaitShutdown() throws InterruptedException {
        serverChannel.closeFuture().sync();
    }

    public void stop() {
        log.info("Останавливаем сервер");
        bossGroup.shutdownGracefully();
        workerGroup.shutdownGracefully();
        businessGroup.shutdownGracefully();
    }
}
