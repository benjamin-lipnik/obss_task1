#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <wfdb/wfdb.h>

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s record\n", argv[0]);
        return 1;
    }

    char *rec_path = argv[1];
    char *slash    = strrchr(rec_path, '/');
    char *rec_base = slash ? slash + 1 : rec_path;

    // Open input file
    int nsig = isigopen(rec_path, NULL, 0);
    if (nsig < 1) {
        fprintf(stderr, "isigopen failed for %s\n", rec_path);
        return 2;
    }

    WFDB_Siginfo *s = malloc(nsig * sizeof(WFDB_Siginfo));
    WFDB_Sample  *v = malloc(nsig * sizeof(WFDB_Sample));
    if (!s || !v) { free(s); free(v); return 2; }

    if (isigopen(rec_path, s, nsig) != nsig) {
        fprintf(stderr, "isigopen (2nd call) failed\n");
        free(s);
		free(v);
        return 2;
    }

	// Log stats
    double fs = sampfreq((char*)rec_path);
    printf("Record %s: %d signal(s), fs = %g Hz, %ld samples\n",
           rec_path, nsig, fs, (long)s[0].nsamp);

    char asc_name[256];
    snprintf(asc_name, sizeof(asc_name), "%s.asc", rec_base);
    FILE *asc = fopen(asc_name, "w");
    if (!asc) {
        fprintf(stderr, "cannot open %s\n", asc_name);
        wfdbquit();
        free(s);
		free(v);
        return 2;
    }

    // Calculate parameters from the paper
    int    N_win   = (int)round(0.060 * fs);
    if (N_win < 2) N_win = 2;
    double alpha   = 1.0 - 2.0 / (N_win - 1);
    if (alpha < 0.0) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;

    int    RR_min  = (int)round(0.25 * fs);
    int    QRS_int = (int)round(0.060 * fs);
    double P_th    = -log(0.1) / 0.4;
    double decay   = exp(-P_th / fs);

    printf("Params: alpha=%.4f, RR_min=%d, QRS_int=%d, decay=%.6f\n",
           alpha, RR_min, QRS_int, decay);

    // EWMV state
    double mu_EW  = 0.0;
    double var_EW = 0.0;
    int    first  = 1;

    // State machine
    enum { STATE1, STATE2, STATE3 } state = STATE1;
    int    counter   = 0;
    double th        = 0.0;
    int    R_peakPos = 0;
    double max_val   = -1e300;

    double amp_sum = 0.0;
    int    amp_cnt = 0;
    long   n_peaks = 0;

    long n = 0;
    while (getvec(v) > 0) {
        double x = (double)v[0];

        // EWMV preprocessing
        if (first) {
            mu_EW  = x;
            var_EW = 0.0;
            first  = 0;
        } else {
            double d = x - mu_EW;
            var_EW = (1.0 - alpha) * (var_EW + alpha * d * d);
            mu_EW  = (1.0 - alpha) * x + alpha * mu_EW;
        }
        double vn = var_EW;

		// FSM
        switch (state) {
        case STATE1:
            counter++;
            if (vn > max_val) {
                max_val   = vn;
                R_peakPos = (int)n;
            }
            if (counter > RR_min + QRS_int) {
				{
				    char timestr[32];
				    double t = R_peakPos / fs;
				    long h = (long)(t / 3600.0);
				    long m = (long)((t - h * 3600.0) / 60.0);
				    double s = t - h * 3600.0 - m * 60.0;
				    if (h > 0)
				        snprintf(timestr, sizeof(timestr), "%ld:%02ld:%06.3f", h, m, s);
				    else
				        snprintf(timestr, sizeof(timestr), "%ld:%06.3f", m, s);
				    fprintf(asc, "%s  %7d  N  0  0  0\n", timestr, R_peakPos);
				}
                n_peaks++;
                amp_sum += max_val;
                amp_cnt++;
                counter = (int)n - R_peakPos;
                state   = STATE2;
            }
            break;

        case STATE2:
            counter++;
            if (counter > RR_min) {
                th      = (amp_cnt > 0) ? (amp_sum / amp_cnt) : 0.0;
                counter = 0;
                state   = STATE3;
            }
            break;

        case STATE3:
            th *= decay;
            if (vn > th) {
                state     = STATE1;
                counter   = 1;
                max_val   = vn;
                R_peakPos = (int)n;
            }
            break;
        }

        n++;
    }

    printf("Read %ld samples, detected %ld peaks.\n", n, n_peaks);
    printf("ASCII annotations -> %s\n", asc_name);

    fclose(asc);
    wfdbquit();
    free(s);
    free(v);
    return 0;
}
