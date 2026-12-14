args <- commandArgs(trailingOnly = TRUE)
if (length(args) != 3) {
  stop("Usage: Rscript plot_cut_study.R summary.csv material output.svg")
}

scores <- read.csv(args[1], stringsAsFactors = FALSE)
scores <- scores[scores$Material == args[2] & scores$Region != "whole", ]
scores <- scores[!is.na(scores$MeanDosePerEventGy), ]
if (nrow(scores) == 0) {
  stop("No region dose statistics available for ", args[2])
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
  errors <- ifelse(is.na(data$StdErrGy), 0, data$StdErrGy)
  lower <- min(0, data$MeanDosePerEventGy - errors)
  upper <- max(data$MeanDosePerEventGy + errors)
  y_min <- lower * 1.1
  y_max <- if (upper > 0) upper * 1.1 else 1
  plot(NA, xlim = x_limits, ylim = c(y_min, y_max), axes = FALSE,
       xlab = "Production range cut (mm; log scale)",
       ylab = "Mean dose per event (Gy)",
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
    has_error <- !is.na(series$StdErrGy) & series$StdErrGy > 0
    arrows(x[has_error], series$MeanDosePerEventGy[has_error] - series$StdErrGy[has_error],
           x[has_error], series$MeanDosePerEventGy[has_error] + series$StdErrGy[has_error],
           angle = 90, code = 3, length = 0.035, col = colors[i])
    points(x, series$MeanDosePerEventGy, pch = symbols[i], col = colors[i], cex = 1.1)
  }
}
plot.new()
legend("center", legend = models, col = colors, pch = symbols, bty = "n", cex = 1.2,
       title = "EM model")
mtext(paste("Cs-137", args[2], "dose by scoring region"), outer = TRUE,
      line = 1, cex = 1.3, font = 2)
mtext("Error bars: +/- 1 standard error (when available)", outer = TRUE, line = 0)
dev.off()
