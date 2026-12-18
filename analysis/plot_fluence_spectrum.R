args <- commandArgs(trailingOnly = TRUE)
if (!length(args) %in% c(5, 6)) {
  stop("Usage: Rscript plot_fluence_spectrum.R fluence.csv material model particle output.svg [height-cm]")
}

scores <- read.csv(args[1], stringsAsFactors = FALSE)
required <- c("Material", "EMModel", "ProductionCutMm", "Repeat", "Region",
              "Particle", "Bin", "LowerEnergyKeV", "UpperEnergyKeV",
              "MeanFluencePerEventPerCm2")
if (!all(required %in% names(scores))) stop("Missing fluence spectrum columns in ", args[1])
scores <- scores[scores$Material == args[2] & scores$EMModel == args[3] &
                 scores$Particle == args[4], ]
height_label <- ""
if ("HeightCm" %in% names(scores)) {
  if (length(args) == 6) {
    height <- as.numeric(args[6])
    if (!is.finite(height)) stop("Invalid height")
    scores <- scores[!is.na(scores$HeightCm) & scores$HeightCm == height, ]
  } else if (anyNA(scores$HeightCm) || length(unique(scores$HeightCm)) != 1) {
    stop("Select a single height for plotting")
  }
  if (nrow(scores)) height_label <- paste("-", unique(scores$HeightCm), "cm")
} else if (length(args) == 6) {
  stop("Missing HeightCm column")
}
if (nrow(scores) == 0) stop("No fluence spectra for requested configuration")

finite <- scores[scores$Bin > 0 & !is.na(scores$UpperEnergyKeV), ]
if (nrow(finite) == 0 || any(!is.finite(finite$LowerEnergyKeV)) ||
    any(!is.finite(finite$UpperEnergyKeV)) ||
    any(finite$LowerEnergyKeV <= 0 | finite$UpperEnergyKeV <= finite$LowerEnergyKeV) ||
    any(!is.finite(finite$MeanFluencePerEventPerCm2)) ||
    any(finite$MeanFluencePerEventPerCm2 < 0)) {
  stop("Invalid finite-bin fluence spectrum")
}
finite$density <- finite$MeanFluencePerEventPerCm2 /
                  (finite$UpperEnergyKeV - finite$LowerEnergyKeV)
cuts <- sort(unique(finite$ProductionCutMm))
repeats <- sort(unique(finite$Repeat))
regions <- sort(unique(finite$Region))
colors <- hcl.colors(length(cuts), "Dark 3")
line_types <- rep_len(c(1, 2, 3, 4, 5, 6), length(repeats))
x_limits <- range(c(finite$LowerEnergyKeV, finite$UpperEnergyKeV))

svg(args[5], width = 12, height = 10, onefile = TRUE)
par(mfrow = c(3, 2), mar = c(4, 5.5, 3, 1), oma = c(2, 0, 3, 0))
for (region in regions) {
  data <- finite[finite$Region == region, ]
  positive <- data$density > 0
  if (!any(positive)) {
    plot.new()
    title(main = sprintf("Region %d", region))
    text(0.5, 0.5, "No nonzero finite-bin fluence")
    next
  }
  y_limits <- range(data$density[positive])
  if (y_limits[1] == y_limits[2]) y_limits <- y_limits * c(0.5, 2)
  plot(NA, xlim = x_limits, ylim = y_limits, log = "xy",
       xlab = "Pre-step kinetic energy (keV)",
       ylab = expression("Fluence per event (cm"^{-2}*" keV"^{-1}*")"),
       main = sprintf("Region %d", region))
  for (i in seq_along(cuts)) {
    for (j in seq_along(repeats)) {
      series <- data[data$ProductionCutMm == cuts[i] & data$Repeat == repeats[j] &
                     data$density > 0, ]
      if (nrow(series) == 0) next
      segments(series$LowerEnergyKeV, series$density,
               series$UpperEnergyKeV, series$density,
               col = colors[i], lty = line_types[j], lwd = 1.5)
    }
  }
}
plot.new()
legend("top", legend = format(cuts, trim = TRUE, scientific = FALSE),
       title = "Production cut (mm)", col = colors, lty = 1, lwd = 1.5, bty = "n")
legend("bottom", legend = paste("Repeat", repeats), title = "Independent runs",
       col = "black", lty = line_types, lwd = 1.5, bty = "n")
particle <- if (args[4] == "gamma") "photon" else if (args[4] == "e-") "electron" else args[4]
mtext(paste("Cs-137", args[2], args[3], particle, "fluence spectra", height_label), outer = TRUE,
      line = 1, cex = 1.3, font = 2)
mtext("Finite bins only; zero bins are omitted on the logarithmic scale", outer = TRUE, line = 0)
dev.off()
