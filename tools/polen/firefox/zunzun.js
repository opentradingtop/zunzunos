// Ajustes de Firefox para ZunzunOS (Polen). Son valores de partida: en about:config se pueden cambiar.
// Dibujo solo con el procesador: no hay GPU
pref("gfx.webrender.software", true);
pref("gfx.webrender.software.opengl", false);
pref("gfx.x11-egl.force-disabled", true);
pref("layers.acceleration.disabled", true);
pref("webgl.disabled", true);
pref("media.hardware-video-decoding.enabled", false);
pref("widget.dmabuf.enabled", false);
// Menos procesos: cada uno cuesta memoria
pref("fission.autostart", false);
pref("dom.ipc.processCount", 2);
pref("dom.ipc.processPrelaunch.enabled", false);
pref("dom.ipc.forkserver.enable", false);
pref("network.process.enabled", false);
// La red de ZunzunOS: IPv4 y sin QUIC
pref("network.dns.disableIPv6", true);
pref("network.http.http3.enable", false);
pref("network.manage-offline-status", false);
pref("network.connectivity-service.enabled", false);
pref("network.captive-portal-service.enabled", false);
// Sin telemetria, estudios ni pantallas de bienvenida
pref("datareporting.policy.dataSubmissionEnabled", false);
pref("datareporting.healthreport.uploadEnabled", false);
pref("toolkit.telemetry.enabled", false);
pref("toolkit.telemetry.unified", false);
pref("toolkit.telemetry.archive.enabled", false);
pref("app.shield.optoutstudies.enabled", false);
pref("app.normandy.enabled", false);
pref("browser.aboutwelcome.enabled", false);
pref("trailhead.firstrun.branches", "nofirstrun-empty");
pref("browser.shell.checkDefaultBrowser", false);
pref("browser.startup.homepage_override.mstone", "ignore");
pref("browser.tabs.warnOnClose", false);
pref("app.update.enabled", false);
// Sin conexiones que nadie ha pedido (region, portada con anuncios, precargas)
pref("browser.region.update.enabled", false);
pref("browser.region.network.url", "");
pref("browser.newtabpage.activity-stream.feeds.topsites", true);
pref("browser.newtabpage.activity-stream.showSponsored", false);
pref("browser.newtabpage.activity-stream.showSponsoredTopSites", false);
pref("browser.newtabpage.activity-stream.feeds.section.topstories", false);
pref("media.gmp-manager.url", "");
pref("media.gmp-gmpopenh264.enabled", false);
pref("media.gmp-provider.enabled", false);
pref("network.prefetch-next", false);
pref("browser.pagethumbnails.capturing_disabled", true);   // las miniaturas vuelven a abrir cada pagina en un navegador oculto
pref("network.predictor.enabled", false);
// El marco de la ventana lo pone ZunzunOS
pref("browser.tabs.inTitlebar", 0);
pref("widget.use-xdg-desktop-portal.file-picker", 0);
pref("widget.use-xdg-desktop-portal.mime-handler", 0);
pref("accessibility.force_disabled", 1);
// Idioma y formatos: los del sistema (el paquete lleva espanol e ingles). Diccionario espanol
pref("intl.locale.requested", "");
pref("intl.regional_prefs.use_os_locales", true);
pref("extensions.autoDisableScopes", 0);
pref("spellchecker.dictionary_path", "/usr/share/hunspell");
// Las descargas van a Descargas, dentro de los documentos del usuario
pref("browser.download.folderList", 1);
pref("browser.download.manager.addToRecentDocs", false);
// Sonido por ALSA (tools/polen/alsa.c)
pref("media.cubeb.backend", "alsa");
// La copia del perfil al disco se hace al cerrar: guardar la sesion a menudo no sirve de nada
pref("browser.sessionstore.interval", 60000);
pref("browser.cache.disk.enable", false);
pref("browser.cache.memory.capacity", 131072);
