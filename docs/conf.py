project = 'LwMQ'
copyright = 'Axel Rietschin Software Development, LLC, a Washington State registered company. UBI: 605 199 861'
author = 'Axel Rietschin'
release = '1.0'

extensions = [
    'sphinx_rtd_theme',
    'sphinx_copybutton',
    'sphinx_inline_svg',
    'sphinxcontrib.mermaid'
]

html_static_path = ['_static']
html_extra_path = ['../llms.txt']
html_theme = "sphinx_rtd_theme"

html_theme_options = {
    'analytics_anonymize_ip': False,
    'logo_only': False,
    'prev_next_buttons_location': 'bottom',
    'style_external_links': False,
    'vcs_pageview_mode': '',
    'style_nav_header_background': '#2980B9',
    'flyout_display': 'hidden',
    'version_selector': True,
    'language_selector': True,
    'collapse_navigation': True,
    'sticky_navigation': True,
    'navigation_depth': 4,
    'includehidden': True,
    'titles_only': False
}

html_css_files = [
    'css/custom.css',
]

html_show_sphinx = False

def setup(app):
    app.add_js_file("js/diagrams.js")
    app.add_js_file("sc.js")
    app.add_js_file("https://www.statcounter.com/counter/counter.js")
    app.add_js_file("ga.js")
    app.add_js_file("https://www.googletagmanager.com/gtag/js?id=G-VW7BZSSV48")

mermaid_params = ['-p', 'puppeteer-config.json']

# Windows SDK typedefs are external to the LwMQ API reference.
# Keep other missing identifiers and cross-references visible in strict builds.
nitpick_ignore = [
    ('c:identifier', 'ALG_ID'),
    ('c:identifier', 'BOOL'),
    ('c:identifier', 'BYTE'),
    ('c:identifier', 'DWORD'),
    ('c:identifier', 'HCRYPTPROV'),
    ('c:identifier', 'LONG'),
    ('c:identifier', 'LONG_PTR'),
    ('c:identifier', 'PBYTE'),
    ('c:identifier', 'PCVOID'),
    ('c:identifier', 'PCWSTR'),
    ('c:identifier', 'PUINT32'),
    ('c:identifier', 'PUINT64'),
    ('c:identifier', 'PULONG'),
    ('c:identifier', 'PULONG64'),
    ('c:identifier', 'PULONGLONG'),
    ('c:identifier', 'PUSHORT'),
    ('c:identifier', 'PVOID'),
    ('c:identifier', 'SIZE_T'),
    ('c:identifier', 'UINT32'),
    ('c:identifier', 'UINT64'),
    ('c:identifier', 'ULONG'),
    ('c:identifier', 'ULONG64'),
    ('c:identifier', 'ULONGLONG'),
    ('c:identifier', 'USHORT'),
    ('c:identifier', 'WORD'),
    ('c:identifier', 'CHAR'),
    ('c:identifier', 'FILETIME'),
    ('c:identifier', 'FLOAT'),
    ('c:identifier', 'PCHAR'),
    ('c:identifier', 'PCSTR'),
    ('c:identifier', 'PSIZE_T'),
    ('c:identifier', 'PUINT16'),
    ('c:identifier', 'PWCHAR'),
    ('c:identifier', 'REFGUID'),
    ('c:identifier', 'VOID'),
    ('c:identifier', 'WCHAR'),
]
