.pragma library

// "18,9°" in the phone's locale, or a dash when unknown.
function temperature(value) {
    if (value === undefined || isNaN(value))
        return "–"
    return Number(value).toLocaleString(Qt.locale(), "f", 1) + "°"
}

function time(date) {
    if (!date || isNaN(date.getTime()))
        return ""
    return Qt.formatTime(date, Qt.locale().timeFormat(Locale.ShortFormat))
}
