package com.hometv.launcher;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.After;
import org.junit.Test;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.InetAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** Kijkluister: de telefoonpagina voor een IPTV-lijst: de pagina, de code, een lijst sturen en wat geweigerd wordt. */
public class KlTvInboxTest {
    private final List<String> got = new ArrayList<>();
    private long now = 1_000_000L;
    private final KlTvInbox inbox = new KlTvInbox("K7QM-4PXT", "<!doctype html>pagina", o -> {
        if (o.optString("url").isEmpty()) return "bad_url";
        got.add(o.optString("url"));
        return null;
    }, () -> now);

    @After
    public void stop() {
        inbox.stop();
    }

    private String send(int port, String method, String path, String code, String body) throws IOException {
        try (Socket s = new Socket(InetAddress.getLoopbackAddress(), port)) {
            byte[] b = body.getBytes(StandardCharsets.UTF_8);
            String head = method + " " + path + " HTTP/1.1\r\nHost: tv\r\n"
                    + (code == null ? "" : "Authorization: Bearer " + code + "\r\n")
                    + "Content-Type: application/json\r\nContent-Length: " + b.length + "\r\n\r\n";
            s.getOutputStream().write(head.getBytes(StandardCharsets.US_ASCII));
            s.getOutputStream().write(b);
            s.getOutputStream().flush();
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            InputStream in = s.getInputStream();
            byte[] buf = new byte[1024];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            return out.toString("UTF-8");
        }
    }

    @Test
    public void servesThePageAndTakesAList() throws IOException {
        int port = inbox.start(0);
        assertTrue(send(port, "GET", "/tv", null, "").endsWith("pagina"));
        assertTrue(send(port, "POST", "/tv", "k7qm4pxt", "{\"url\":\"http://a/b.m3u\"}").endsWith("{\"result\":\"ok\"}"));
        assertEquals("http://a/b.m3u", got.get(0));
        assertTrue(send(port, "POST", "/tv", "K7QM-4PXT", "{}").contains("bad_url"));
        assertTrue(send(port, "POST", "/tv", "K7QM-4PXT", "geen json").contains("bad_request"));
        assertTrue(send(port, "GET", "/andere", null, "").contains("404"));
    }

    @Test
    public void locksAfterWrongCodes() throws IOException {
        int port = inbox.start(0);
        for (int i = 0; i < NoteInbox.MAX_WRONG; i++) {
            assertTrue(send(port, "POST", "/tv", "AAAA-AAAA", "{\"url\":\"http://a\"}").contains("wrong_code"));
        }
        assertTrue(send(port, "POST", "/tv", "K7QM-4PXT", "{\"url\":\"http://a\"}").contains("locked"));
        assertTrue(got.isEmpty());
        now += NoteInbox.LOCKOUT_MS;
        assertTrue(send(port, "POST", "/tv", "K7QM-4PXT", "{\"url\":\"http://a\"}").contains("ok"));
    }
}
