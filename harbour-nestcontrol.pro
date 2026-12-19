TEMPLATE = subdirs

SUBDIRS = core tests app
tests.depends = core
app.depends = core

OTHER_FILES += rpm/harbour-nestcontrol.spec README.md tools/nest_auth.py

license.files = LICENSE
license.path = /usr/share/licenses/harbour-nestcontrol
INSTALLS += license
