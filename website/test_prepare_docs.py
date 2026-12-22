"""Checks the website staging: python website/test_prepare_docs.py"""

import os
import tempfile
import unittest

from prepare_docs import convert_alerts, page_url, rewrite_page, rewrite_target, stage


VIDEO_URL = "https://github.com/user-attachments/assets/914092e7-1f09-4832-85f9-01eeb9a11499"


class GithubOnlyContent(unittest.TestCase):
    def test_github_video_becomes_a_local_video_player(self):
        page = rewrite_page(f"Intro\n\n{VIDEO_URL}\n\nMore", "README.md", "index.md")
        self.assertNotIn(VIDEO_URL, page)
        self.assertIn('<video controls preload="metadata" playsinline', page)
        # Plays on its own: muted (it has no sound), looping, like a GIF.
        self.assertIn('autoplay muted loop', page)
        self.assertIn('src="media/video/mk2-presentation.mp4"', page)
        self.assertIn('poster="media/video/mk2-presentation-poster.jpg"', page)

    def test_video_player_is_full_width_and_centred(self):
        page = rewrite_page(VIDEO_URL + "\n", "README.md", "index.md")
        self.assertIn('style="display:block;margin:0 auto;width:100%;max-width:100%"', page)
        self.assertNotIn('width="100%"', page)

    def test_github_video_in_a_french_docs_page_points_at_the_built_media(self):
        # fr/hardware/ -> media/ at the site root
        page = rewrite_page(VIDEO_URL + "\n", "docs/print.fr.md", "print.fr.md")
        self.assertIn('src="../../media/video/mk2-presentation.mp4"', page)
        self.assertIn('poster="../../media/video/mk2-presentation-poster.jpg"', page)

    def test_unknown_attachment_stays_a_link(self):
        url = "https://github.com/user-attachments/assets/00000000-0000-0000-0000-000000000000"
        self.assertIn(f"[{url}]({url})", rewrite_page(url + "\n", "README.md", "index.md"))

    def test_github_only_blocks_are_dropped_on_the_site(self):
        text = "A\n<!-- github-only -->\n**[Read the docs on the website](https://x)**\n<!-- /github-only -->\nB"
        page = rewrite_page(text, "README.md", "index.md")
        self.assertNotIn("Read the docs", page)
        self.assertIn("A", page)
        self.assertIn("B", page)

    def test_website_only_blocks_are_shown_on_the_site(self):
        # Hidden on GitHub inside an HTML comment, unwrapped by the staging.
        text = 'A\n<!-- website-only\n<iframe src="https://x"></iframe>\n/website-only -->\nB'
        page = rewrite_page(text, "README.md", "index.md")
        self.assertIn('A\n<iframe src="https://x"></iframe>\nB', page)
        self.assertNotIn("website-only", page)


class RewriteTarget(unittest.TestCase):
    def md(self, target, src, dst):
        return rewrite_target(target, src, dst, False)

    def test_readme_links_to_docs_point_at_the_staged_pages(self):
        self.assertEqual(self.md("docs/install.md", "README.md", "index.md"), "install.md")
        self.assertEqual(self.md("docs/releasing.md#channels", "README.md", "index.md"), "releasing.md#channels")

    def test_root_pages_are_renamed(self):
        self.assertEqual(self.md("../SUPPORT.md", "docs/install.md", "install.md"), "support.md")
        self.assertEqual(self.md("CONTEXT.md", "README.md", "index.md"), "glossary.md")
        self.assertEqual(self.md("../../SECURITY.md", "docs/adr/0001-x.md", "adr/0001-x.md"), "../security.md")

    def test_images_point_at_the_staged_copies(self):
        self.assertEqual(self.md("media/banner/b.jpg", "README.md", "index.md"), "media/banner/b.jpg")
        self.assertEqual(self.md("images/wiring.svg", "docs/wiring.md", "wiring.md"), "images/wiring.svg")

    def test_files_outside_the_site_go_to_github(self):
        self.assertEqual(self.md("../stls/mk3/a.stl", "docs/print.md", "print.md"),
                         "https://github.com/vistorx/CatWandConnect/blob/main/stls/mk3/a.stl")
        self.assertEqual(self.md("AGENTS.md", "README.md", "index.md"),
                         "https://github.com/vistorx/CatWandConnect/blob/main/AGENTS.md")
        self.assertEqual(self.md("media/README.md", "README.md", "index.md"),
                         "https://github.com/vistorx/CatWandConnect/blob/main/media/README.md")

    def test_folders_go_to_github_unless_indexed(self):
        self.assertEqual(self.md("stls/mk3/", "README.md", "index.md"),
                         "https://github.com/vistorx/CatWandConnect/tree/main/stls/mk3")
        self.assertEqual(self.md("docs/adr/", "README.md", "index.md"), "adr/index.md")
        self.assertEqual(self.md("agents/", "docs/getting-started.md", "getting-started.md"), "agents/index.md")

    def test_urls_and_anchors_are_kept(self):
        for target in ("https://discord.gg/x", "#see-it", "mailto:a@b.c"):
            self.assertEqual(self.md(target, "README.md", "index.md"), target)

    def test_raw_html_links_use_built_urls(self):
        html = lambda t, src, dst: rewrite_target(t, src, dst, True)
        self.assertEqual(html("docs/install.md", "README.md", "index.md"), "install/")
        self.assertEqual(html("media/buttons/install.svg", "README.md", "index.md"), "media/buttons/install.svg")
        self.assertEqual(html("../media/buttons/install.svg", "docs/install.md", "install.md"),
                         "../media/buttons/install.svg")


    def test_french_pages_link_to_french_pages(self):
        self.assertEqual(self.md("docs/install.fr.md", "README.fr.md", "index.fr.md"), "install.fr.md")
        self.assertEqual(self.md("SUPPORT.fr.md", "README.fr.md", "index.fr.md"), "support.fr.md")
        self.assertEqual(self.md("../SUPPORT.fr.md", "docs/install.fr.md", "install.fr.md"), "support.fr.md")
        self.assertEqual(self.md("media/banner/b.jpg", "README.fr.md", "index.fr.md"), "media/banner/b.jpg")

    def test_raw_html_links_between_languages(self):
        html = lambda t, src, dst: rewrite_target(t, src, dst, True)
        self.assertEqual(html("README.fr.md", "README.md", "index.md"), "fr/")
        self.assertEqual(html("README.md", "README.fr.md", "index.fr.md"), "../")
        self.assertEqual(html("docs/install.fr.md", "README.fr.md", "index.fr.md"), "install/")
        self.assertEqual(html("media/buttons/install.svg", "README.fr.md", "index.fr.md"), "../media/buttons/install.svg")


class Pages(unittest.TestCase):
    def test_french_page_urls_live_under_fr(self):
        self.assertEqual(page_url("index.fr.md"), "fr/")
        self.assertEqual(page_url("install.fr.md"), "fr/install/")


    def test_github_alerts_become_admonitions(self):
        self.assertEqual(convert_alerts("> [!NOTE]\n> Line one\n>\n> Line two\n\nAfter"),
                         "!!! note\n    Line one\n\n    Line two\n\nAfter")

    def test_french_alerts_have_a_french_title(self):
        self.assertIn('!!! warning "Attention"', rewrite_page("> [!WARNING]\n> Doucement", "docs/wiring.fr.md", "wiring.fr.md"))
        self.assertIn("!!! warning\n", rewrite_page("> [!WARNING]\n> Slowly", "docs/wiring.md", "wiring.md"))

    def test_home_page_hides_the_side_navigation(self):
        self.assertTrue(rewrite_page("# Hi\n", "README.md", "index.md").startswith("---\nhide:"))
        self.assertTrue(rewrite_page("# Salut\n", "README.fr.md", "index.fr.md").startswith("---\nhide:"))

    def test_stage_builds_the_home_page_and_indexes(self):
        with tempfile.TemporaryDirectory() as out:
            stage(out)
            for page in ("index.md", "index.fr.md", "support.fr.md", "install.fr.md", "support.md", "glossary.md", "install.md", "adr/index.md",
                         "agents/index.md", "media/logo/logo.svg", "images/wiring.svg"):
                self.assertTrue(os.path.exists(os.path.join(out, page)), page)
            with open(os.path.join(out, "index.md")) as f:
                self.assertIn("/CatWandConnect/flasher/", f.read())


if __name__ == "__main__":
    unittest.main()
