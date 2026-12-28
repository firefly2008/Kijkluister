package com.hometv.launcher;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.json.JSONObject;
import org.junit.Test;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.zip.GZIPOutputStream;

/** Kijkluister: zenderlijst, gids, kanaalnummers, bronnen en teletekst. */
public class KlParsersTest {
    private static KlChannel channel(String name, String epg, int number) {
        return new KlChannel(name, "", "g", "http://x/" + name, epg, "", "", number);
    }

    @Test
    public void m3uReadsNamesGroupsAndHeaders() throws IOException {
        KlM3u m = KlM3u.parse(new StringReader("\uFEFF#EXTM3U x-tvg-url=\"http://gids/a.xml,http://gids/b.xml\"\n"
                + "#EXTINF:-1 tvg-id=\"NPO1.nl@HD\" tvg-chno=\"7\" tvg-logo=\"http://l/1.png\" group-title=\"NL;Publiek\",NPO 1, extra\n"
                + "#EXTVLCOPT:http-user-agent=Tv/1\n#EXTVLCOPT:http-referrer=http://r/\nhttp://s/1.m3u8\n\n"
                + "#EXTINF:-1 tvg-name=\"a, b\" group-title=\"\",Kaal\r\nhttps://s/2\r\n"
                + "#EXTINF:-1,Een film\nhttp://s/movie/u/p/3.mkv\n"
                + "#EXTINF:-1,Geen adres\nrtmp://s/4\nhttp://los.adres/5\n"), "Overig");
        assertTrue(m.valid);
        assertEquals("http://gids/a.xml", m.guideUrl);
        assertEquals(2, m.channels.size());
        KlChannel c = m.channels.get(0);
        assertEquals("NPO 1, extra", c.name);
        assertEquals("NL", c.group);
        assertEquals("NPO1.nl@HD", c.epgId);
        assertEquals("Tv/1", c.userAgent);
        assertEquals("http://r/", c.referrer);
        assertEquals(7, c.number);
        KlChannel d = m.channels.get(1);
        assertEquals("Kaal", d.name);
        assertEquals("Overig", d.group);
        assertEquals("", d.userAgent);
    }

    @Test
    public void m3uRefusesAnErrorPage() throws IOException {
        KlM3u m = KlM3u.parse(new StringReader("<html>\nhttp://login\n</html>"), "x");
        assertFalse(m.valid);
        assertTrue(m.channels.isEmpty());
    }

    private static final String GUIDE = "<?xml version=\"1.0\"?><!DOCTYPE tv SYSTEM \"http://niet.ophalen/xmltv.dtd\"><tv>"
            + "<channel id=\"NPO1.nl\"><display-name>NPO 1</display-name></channel>"
            + "<channel id=\"r4\"><display-name>RTL 4 HD</display-name></channel>"
            + "<channel id=\"weg\"><display-name>Niet in de lijst</display-name></channel>"
            + "<programme start=\"20261228190000 +0000\" stop=\"20261228193000 +0000\" channel=\"NPO1.nl\"><title>Later</title></programme>"
            + "<programme start=\"20261228190000 +0100\" stop=\"20261228193000 +0100\" channel=\"NPO1.nl\"><title>Journaal &amp; weer</title>"
            + "<sub-title>Avond</sub-title><desc>Nieuws.</desc></programme>"
            + "<programme start=\"20261228180000 +0000\" stop=\"20261228190000 +0000\" channel=\"r4\"><title>Soap</title></programme>"
            + "<programme start=\"20261228180000 +0000\" stop=\"20261228190000 +0000\" channel=\"weg\"><title>X</title></programme>"
            + "<programme start=\"20251228180000 +0000\" stop=\"20251228190000 +0000\" channel=\"r4\"><title>Oud</title></programme></tv>";

    @Test
    public void guideMatchesByIdAndName() throws IOException {
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        try (GZIPOutputStream g = new GZIPOutputStream(zip)) {
            g.write(GUIDE.getBytes(StandardCharsets.UTF_8));
        }
        KlChannel npo = channel("Eerste net", "npo1.nl@HD", 0), rtl = channel("NL: RTL 4 FHD", "", 0);
        long at = KlEpg.time("20261228181000 +0000");
        for (byte[] file : new byte[][]{zip.toByteArray(), GUIDE.getBytes(StandardCharsets.UTF_8)}) {
            KlEpg e = KlEpg.parse(new ByteArrayInputStream(file), Arrays.asList(npo, rtl), at - 3600_000L, at + 86_400_000L);
            assertEquals("Journaal & weer", e.now(npo, at).title);
            assertEquals("Avond. Nieuws.", e.now(npo, at).text);
            assertEquals("Later", e.from(npo, at, 5).get(1).title);
            assertEquals(1, e.of(rtl).size());
            assertEquals("Soap", e.now(rtl, at).title);
            assertEquals(1 / 6f, e.now(rtl, at).progress(at), 0.001f);
            assertNull(e.now(channel("Onbekend", "", 0), at));
        }
    }

    @Test
    public void guideTimes() {
        assertEquals(KlEpg.time("20261228180000 +0000"), KlEpg.time("20261228190000 +0100"));
        assertEquals(KlEpg.time("20261228180000"), KlEpg.time("20261228130000 -0500"));
        assertEquals(0, KlEpg.time("morgen"));
        assertEquals(0, KlEpg.time(null));
    }

    @Test
    public void numbersKeepTheProvidersAndFillTheGaps() {
        KlChannel a = channel("a", "", 0), b = channel("b", "", 1), c = channel("c", "", 1), d = channel("d", "", 0);
        Map<String, Integer> n = KlNumbers.of(Arrays.asList(a, b, c, d));
        assertEquals(1, (int) n.get(b.id()));
        assertEquals(2, (int) n.get(a.id()));
        assertEquals(3, (int) n.get(c.id()));
        assertEquals(4, (int) n.get(d.id()));
    }

    @Test
    public void names() {
        assertEquals("1Twente TV", KlNames.clean("1Twente TV (1080p) [Not 24/7]"));
        assertEquals("L1 (Limburg)", KlNames.clean("L1 (Limburg)"));
        assertEquals("OB", KlNames.initials("Omroep Brabant TV"));
        assertEquals("1", KlNames.initials("100%"));
    }

    @Test
    public void sourcesSurviveSavingAndRefuseNonsense() throws Exception {
        String[] why = new String[1];
        KlSource s = KlSource.from(new JSONObject().put("type", "xtream").put("url", "tv.example.nl:8080")
                .put("user", "u").put("pass", "p|\"w"), "id1", why);
        assertNotNull(s);
        assertEquals("http://tv.example.nl:8080", s.url);
        assertEquals("tv.example.nl", s.name);
        List<KlSource> back = KlSource.list(KlSource.json(Arrays.asList(s)));
        assertEquals("p|\"w", back.get(0).pass);
        assertEquals("id1", back.get(0).id);
        assertNull(KlSource.from(new JSONObject().put("url", "file:///etc/passwd"), "x", why));
        assertEquals("bad_url", why[0]);
        assertNull(KlSource.from(new JSONObject().put("type", "xtream").put("url", "http://a.nl"), "x", why));
        assertEquals("no_login", why[0]);
        assertTrue(KlSource.list("kapot").isEmpty());
    }

    @Test
    public void teletextReadsColoursMosaicAndLinks() {
        KlNos p = KlNos.parse("{\"prevPage\":\"100\",\"nextPage\":\"102\",\"prevSubPage\":\"\",\"nextSubPage\":\"101-02\","
                + "\"fastTextLinks\":[{\"title\":\"sport\",\"page\":\"601\"}],\"content\":\""
                + " 101\\n<span class=\\\"red bg-blue \\\">A&#xF07f;&amp;</span> <a class=\\\"yellow\\\" href=\\\"#104-2\\\">104</a>\\n\"}");
        assertNotNull(p);
        assertEquals("102", p.next);
        assertEquals("101-02", p.nextSub);
        assertEquals("601", p.colours.get(0)[1]);
        int row = KlNos.COLUMNS;
        assertEquals('A', p.text[row]);
        assertEquals(1, p.fg[row]);
        assertEquals(4, p.bg[row]);
        assertEquals(63, p.mosaic[row + 1]);
        assertEquals('&', p.text[row + 2]);
        assertEquals(1, p.links.size());
        assertEquals("104-2", p.links.get(0).page);
        assertEquals(4, p.links.get(0).column);
        assertEquals(3, p.links.get(0).length);
    }

    @Test
    public void teletextFindsPageNumbersWithoutLinks() {
        KlNos p = KlNos.parse("{\"content\":\"102\\nWeer 702 en 12.500 en 300%\"}");
        assertEquals(1, p.links.size());
        assertEquals("702", p.links.get(0).page);
        assertNull(KlNos.parse("{}"));
        assertNull(KlNos.parse("<html>"));
        assertFalse(KlNos.validPage("901"));
        assertTrue(KlNos.validPage("101-2"));
    }

    @Test
    public void builtInListsAreComplete() {
        assertEquals(17, KlDutch.REGIONAL_TV.length);
        assertEquals(44, KlDutch.RADIO.length);
        for (KlDutch.Station s : KlDutch.RADIO) assertTrue(s.name, s.streams.length > 0 && s.streams[0].startsWith("http"));
    }
}
