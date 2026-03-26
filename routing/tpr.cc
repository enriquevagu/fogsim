/*
 FOGSim, simulator for interconnection networks.
 http://fuentesp.github.io/fogsim/
 Copyright (C) 2017 University of Cantabria

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include "tpr.h"

#define BENIGN 0
#define MIXED 1
#define ADVERSARIAL 2
#define TPR_CLASS_OPTS 3

bool tpr::misrouteCondition(flitModule * flit, int inPort) {
    // TPR algorithm only for injection packets and destined to network
    if (inPort < g_p_computing_nodes_per_router && flit->sourceSW != flit->destSwitch) { 
        char injection, transit, classification;
        float inj, tra;
        assert(flit->sourceSW == this->switchM->label);
        /* Distinguish between INTRA or INTER group traffic */
        if (flit->sourceGroup == flit->destGroup) { // INTRA group traffic
            inj = this->switchM->tprGetIntraInjCounterForPacket(flit); // loc_intra/localimpact_intra
            tra = this->switchM->tprGetIntraTranCounterForPacket(flit); // nonloc_intra/nonlocalimpact_intra
            // Injection clasification
            if (inj < g_tpr_intra_low_inj)
                injection = BENIGN;
            else if (inj > g_tpr_intra_high_inj)
                injection = ADVERSARIAL; 
            else
                injection = MIXED;
            // Transit clasification
            if (tra < g_tpr_intra_low_tra)
                transit = BENIGN;
            else if (tra > g_tpr_intra_high_tra)
                transit = ADVERSARIAL;
            else
                transit = MIXED;
            // Based on the classification modify the ugal threshold
            this->switchM->ugal_local_threshold = g_tpr_intra_ugal_threshold_values[transit * TPR_CLASS_OPTS + injection];
            flit->tprIntraClassification = transit * TPR_CLASS_OPTS + injection;
        } else { // INTER group traffic
            if (g_tpr_combine_period == 0)
                inj = this->switchM->tprGetInterInjCounterForPacket(flit); // loc_inter/localimpact_inter
            else
                inj = this->switchM->tprGetCombinedInterInjCounterForGroup(flit->destGroup);
            tra = this->switchM->tprGetInterTranCounterForPacket(flit); // nonloc_inter/nonlocalimpact_inter
            // Injection clasification
            if (inj < g_tpr_inter_low_inj)
                injection = BENIGN;
            else if (inj > g_tpr_inter_high_inj)
                injection = ADVERSARIAL; 
            else
                injection = MIXED;
            // Transit clasification
            if (tra < g_tpr_inter_low_tra)
                transit = BENIGN;
            else if (tra > g_tpr_inter_high_tra)
                transit = ADVERSARIAL;
            else
                transit = MIXED;
            // Based on the classification modify the ugal threshold
            this->switchM->ugal_local_threshold = g_tpr_inter_ugal_threshold_values[transit * TPR_CLASS_OPTS + injection];
            flit->tprInterClassification = transit * TPR_CLASS_OPTS + injection;
        }
    }
    return sourceAdp::misrouteCondition(flit, inPort);
}
