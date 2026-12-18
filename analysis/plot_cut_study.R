args <- commandArgs(trailingOnly = TRUE)
if (!length(args) %in% c(3, 4, 5)) {
  stop("Usage: Rscript plot_cut_study.R summary.csv material output.svg [quantity] [height-cm]")
}

quantity <- if (length(args) >= 4) args[4] else "dose"
score <- switch(quantity,
  dose = list(mean = "MeanDosePerEventGy", stderr = "StdErrGy",
              label = "dose", unit = "Gy"),
  edep = list(mean = "MeanEdepPerEventMeV", stderr = "StdErrEdepMeV",
              label = "energy deposit", unit = "MeV"),
  `track-length` = list(mean = "MeanTrackLengthPerEventMm", stderr = "StdErrTrackLengthMm",
                        label = "charged track length", unit = "mm"),
  `photon-fluence` = list(mean = "MeanPhotonFluencePerEventPerCm2",
                          stderr = "StdErrPhotonFluencePerCm2",
                          label = "photon fluence", unit = "cm^-2"),
  `electron-fluence` = list(mean = "MeanElectronFluencePerEventPerCm2",
                            stderr = "StdErrElectronFluencePerCm2",
                            label = "electron fluence", unit = "cm^-2"),
  stop("Unknown score quantity: ", quantity)
)
scores <- read.csv(args[1], stringsAsFactors = FALSE)
if (!all(c(score$mean, score$stderr) %in% names(scores))) {
  stop("Missing ", score$label, " statistics in ", args[1])
}
scores <- scores[scores$Material == args[2] & scores$Region != "whole", ]
height_label <- ""
if ("HeightCm" %in% names(scores)) {
  if (length(args) == 5) {
    height <- as.numeric(args[5])
    if (!is.finite(height)) stop("Invalid height")
    scores <- scores[!is.na(scores$HeightCm) & scores$HeightCm == height, ]
  } else if (anyNA(scores$HeightCm) || length(unique(scores$HeightCm)) != 1) {
    stop("Select a single height for plotting")
  }
  if (nrow(scores)) height_label <- paste("-", unique(scores$HeightCm), "cm")
} else if (length(args) == 5) {
  stop("Missing HeightCm column")
}
scores <- scores[!is.na(scores[[score$mean]]), ]
if (nrow(scores) == 0) {
  stop("No region ", score$label, " statistics available for ", args[2])
}

models <- c("option4", "livermore", "penelope")
colors <- c("#0072B2", "#D55E00", "#009E73")
symbols <- c(16, 17, 15)
regions <- sort(unique(as.integer(scores$Region)))
cuts <- sort(unique(scores$ProductionCutMm))
log_cuts <- log10(cuts)
x_limits <- range(log_cuts)
if (diff(x_limits) == 0) {
  x_limits <- x_limits + c(-0.5, 0.5)
} else {
  x_limits <- x_limits + c(-0.05, 0.05) * diff(x_limits)
}

svg(args[3], width = 12, height = 10, onefile = TRUE)
par(mfrow = c(3, 2), mar = c(4, 5.5, 3, 1), oma = c(2, 0, 3, 0))
for (region in regions) {
  data <- scores[scores$Region == as.character(region), ]
  errors <- ifelse(is.na(data[[score$stderr]]), 0, data[[score$stderr]])
  lower <- min(0, data[[score$mean]] - errors)
  upper <- max(data[[score$mean]] + errors)
  y_min <- lower * 1.1
  y_max <- if (upper > 0) upper * 1.1 else 1
  plot(NA, xlim = x_limits, ylim = c(y_min, y_max), axes = FALSE,
       xlab = "Production range cut (mm; log scale)",
       ylab = sprintf("Mean %s per event (%s)", score$label, score$unit),
       main = sprintf("Region %d (%.3f-%.3f mm)", region,
                      data$InnerRadiusMm[1], data$OuterRadiusMm[1]))
  axis(1, at = log_cuts, labels = format(cuts, scientific = FALSE, trim = TRUE))
  ticks <- pretty(c(y_min, y_max), n = 4)
  ticks <- ticks[ticks >= y_min & ticks <= y_max]
  axis(2, at = ticks, labels = format(ticks, scientific = TRUE, digits = 2),
       las = 1, cex.axis = 0.8)
  box()
  for (i in seq_along(models)) {
    series <- data[data$EMModel == models[i], ]
    if (nrow(series) == 0) next
    x <- log10(series$ProductionCutMm)
    has_error <- !is.na(series[[score$stderr]]) & series[[score$stderr]] > 0
    arrows(x[has_error], series[[score$mean]][has_error] - series[[score$stderr]][has_error],
           x[has_error], series[[score$mean]][has_error] + series[[score$stderr]][has_error],
           angle = 90, code = 3, length = 0.035, col = colors[i])
    points(x, series[[score$mean]], pch = symbols[i], col = colors[i], cex = 1.1)
  }
}
plot.new()
legend("center", legend = models, col = colors, pch = symbols, bty = "n", cex = 1.2,
       title = "EM model")
mtext(paste("Cs-137", args[2], score$label, "by scoring region", height_label), outer = TRUE,
      line = 1, cex = 1.3, font = 2)
mtext("Error bars: +/- 1 standard error (when available)", outer = TRUE, line = 0)
dev.off()
