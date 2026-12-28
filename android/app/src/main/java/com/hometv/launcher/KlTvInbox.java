package com.hometv.launcher;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.SocketException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;

/**
 * Kijkluister: de pagina op je telefoon waarmee je een IPTV-lijst invoert, zoals {@link KeyInbox} dat voor sleutels
 * doet: open zolang Instellingen › Live tv in beeld is, alleen voor apparaten op het thuisnetwerk, en alleen met de code
 * uit de QR. Na {@link NoteInbox#MAX_WRONG} foute codes gaat de pagina even dicht. Er wordt niets gelogd: er staat een
 * wachtwoord in. Gewone Java, getest in KlTvInboxTest.
 */
final class KlTvInbox {
    static final int PORT = 8771;

    interface Handler {
        /** Een nieuwe bron; null als het gelukt is, anders een foutcode voor de pagina. Op de draad van de server. */
        String add(JSONObject source);
    }

    static final class Reply {
        final int status;
        final String body;
        final boolean html;

        Reply(int status, String body, boolean html) {
            this.status = status;
            this.body = body;
            this.html = html;
        }

        static Reply of(int status, String result) {
            return new Reply(status, "{\"result\":\"" + result + "\"}", false);
        }
    }

    private final String code, page;
    private final Handler handler;
    private final NoteInbox.Clock clock;
    private int wrong;
    private long lockedUntil;
    private volatile ServerSocket socket;
    private volatile Socket current;
    private volatile boolean stopped;
    private Thread thread;

    KlTvInbox(String code, String page, Handler handler, NoteInbox.Clock clock) {
        this.code = code;
        this.page = page;
        this.handler = handler;
        this.clock = clock;
    }

    synchronized int start(int port) throws IOException {
        ServerSocket s = new ServerSocket();
        s.setReuseAddress(true);
        s.bind(new InetSocketAddress(port), 4);
        socket = s;
        thread = new Thread(this::loop, "kl-tv-inbox");
        thread.setPriority(Thread.MIN_PRIORITY);
        thread.setDaemon(true);
        thread.start();
        return s.getLocalPort();
    }

    void stop() {
        stopped = true;
        close(current);
        ServerSocket s = socket;
        socket = null;
        close(s);
        Thread t = thread;
        if (t == null || t == Thread.currentThread()) return;
        try {
            t.join(NoteInbox.STOP_WAIT_MS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    private static void close(java.io.Closeable c) {
        if (c == null) return;
        try {
            c.close();
        } catch (IOException ignored) {
            // Gaat toch dicht.
        }
    }

    private void loop() {
        ServerSocket s;
        while ((s = socket) != null) {
            try (Socket c = s.accept()) {
                current = c;
                c.setSoTimeout(NoteInbox.READ_TIMEOUT_MS);
                if (!stopped) write(c.getOutputStream(), serve(c));
            } catch (SocketException e) {
                if (socket == null) return;
            } catch (IOException | RuntimeException | StackOverflowError e) {
                // Eén kapot verzoek stopt de pagina niet.
            } finally {
                current = null;
            }
        }
    }

    private Reply serve(Socket c) {
        if (!NoteInbox.local(c.getInetAddress())) return Reply.of(403, "not_local");
        try {
            return handle(NoteInbox.Request.read(new NoteInbox.Deadline(c.getInputStream(),
                    System.nanoTime() + NoteInbox.REQUEST_DEADLINE_MS * 1_000_000L)));
        } catch (NoteInbox.TooLarge e) {
            return Reply.of(413, "too_long");
        } catch (IOException e) {
            return Reply.of(400, "bad_request");
        }
    }

    Reply handle(NoteInbox.Request q) {
        if (stopped) return Reply.of(503, "closed");
        synchronized (this) {
            long now = clock.now();
            if (now < lockedUntil) return Reply.of(429, "locked");
            if ("GET".equals(q.method) && "/tv".equals(q.path)) return new Reply(200, page, true);
            if (!"POST".equals(q.method) || !"/tv".equals(q.path)) return Reply.of(404, "not_found");
            byte[] a = NoteInbox.normalize(q.bearer).getBytes(StandardCharsets.UTF_8);
            byte[] b = NoteInbox.normalize(code).getBytes(StandardCharsets.UTF_8);
            if (b.length == 0 || !MessageDigest.isEqual(a, b)) {
                if (++wrong >= NoteInbox.MAX_WRONG) {
                    wrong = 0;
                    lockedUntil = now + NoteInbox.LOCKOUT_MS;
                }
                return Reply.of(401, "wrong_code");
            }
            wrong = 0;
        }
        if (!q.json() || NoteInbox.depth(q.body) > 2) return Reply.of(400, "bad_request");
        try {
            String why = handler.add(new JSONObject(q.body));
            return why == null ? Reply.of(200, "ok") : Reply.of(400, why);
        } catch (JSONException | StackOverflowError e) {
            return Reply.of(400, "bad_request");
        }
    }

    private static void write(OutputStream out, Reply r) throws IOException {
        byte[] body = r.body.getBytes(StandardCharsets.UTF_8);
        String head = "HTTP/1.1 " + r.status + " " + (r.status == 200 ? "OK" : "Error") + "\r\n"
                + "Content-Type: " + (r.html ? "text/html" : "application/json") + "; charset=utf-8\r\n"
                + "Content-Length: " + body.length + "\r\n"
                + "Cache-Control: no-store\r\n"
                + (r.html ? "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
                        + "style-src 'unsafe-inline'; connect-src 'self'\r\nReferrer-Policy: no-referrer\r\n" : "")
                + "Connection: close\r\n\r\n";
        out.write(head.getBytes(StandardCharsets.US_ASCII));
        out.write(body);
        out.flush();
    }
}
