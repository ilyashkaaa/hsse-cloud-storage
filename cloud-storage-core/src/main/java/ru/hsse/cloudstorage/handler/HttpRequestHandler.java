package ru.hsse.cloudstorage.handler;

import ru.hsse.cloudstorage.dto.ApiResponse;
import com.fasterxml.jackson.core.JsonProcessingException;
import com.fasterxml.jackson.databind.ObjectMapper;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import io.netty.channel.ChannelFutureListener;
import io.netty.channel.ChannelHandler;
import io.netty.channel.ChannelHandlerContext;
import io.netty.channel.SimpleChannelInboundHandler;
import io.netty.handler.codec.http.DefaultFullHttpResponse;
import io.netty.handler.codec.http.FullHttpRequest;
import io.netty.handler.codec.http.FullHttpResponse;
import io.netty.handler.codec.http.HttpHeaderNames;
import io.netty.handler.codec.http.HttpResponseStatus;
import io.netty.handler.codec.http.HttpUtil;
import io.netty.handler.codec.http.HttpVersion;
import io.netty.handler.codec.http.QueryStringDecoder;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.nio.charset.StandardCharsets;

/**
 * Единственное место, которое знает про Netty: достаёт из HTTP-запроса метод, путь и тело,
 * отдаёт их роутеру и записывает ответ в JSON.
 */
@ChannelHandler.Sharable
public class HttpRequestHandler extends SimpleChannelInboundHandler<FullHttpRequest> {

    private static final Logger log = LoggerFactory.getLogger(HttpRequestHandler.class);

    private static final String FALLBACK_ERROR =
            "{\"error\":\"internal_error\",\"message\":\"Внутренняя ошибка сервера\"}";

    private final Router router;
    private final ObjectMapper objectMapper;

    public HttpRequestHandler(Router router, ObjectMapper objectMapper) {
        this.router = router;
        this.objectMapper = objectMapper;
    }

    @Override
    protected void channelRead0(ChannelHandlerContext ctx, FullHttpRequest request) {
        String method = request.method().name();
        String path = new QueryStringDecoder(request.uri()).path();
        String body = request.content().toString(StandardCharsets.UTF_8);

        ApiResponse response = router.route(method, path, body);
        // Тело запроса не логируем: в нём может быть пароль.
        log.debug("{} {} -> {}", method, path, response.status());

        writeResponse(ctx, request, response);
    }

    private void writeResponse(ChannelHandlerContext ctx, FullHttpRequest request, ApiResponse response) {
        int status = response.status();
        String json;
        try {
            json = objectMapper.writeValueAsString(response.body());
        } catch (JsonProcessingException e) {
            log.error("Не удалось превратить ответ в JSON", e);
            status = 500;
            json = FALLBACK_ERROR;
        }

        ByteBuf content = Unpooled.copiedBuffer(json, StandardCharsets.UTF_8);
        FullHttpResponse httpResponse = new DefaultFullHttpResponse(
                HttpVersion.HTTP_1_1, HttpResponseStatus.valueOf(status), content);
        httpResponse.headers().set(HttpHeaderNames.CONTENT_TYPE, "application/json; charset=UTF-8");
        httpResponse.headers().setInt(HttpHeaderNames.CONTENT_LENGTH, content.readableBytes());

        boolean keepAlive = HttpUtil.isKeepAlive(request);
        HttpUtil.setKeepAlive(httpResponse, keepAlive);
        var future = ctx.writeAndFlush(httpResponse);
        if (!keepAlive) {
            future.addListener(ChannelFutureListener.CLOSE);
        }
    }

    @Override
    public void exceptionCaught(ChannelHandlerContext ctx, Throwable cause) {
        log.warn("Ошибка соединения: {}", cause.toString());
        ctx.close();
    }
}
