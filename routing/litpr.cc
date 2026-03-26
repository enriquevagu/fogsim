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

#include "litpr.h"

candidate litpr::enroute(flitModule * flit, int inPort, int inVC) {
    short offset_i, aux1, aux2;
    candidate aux_c;
    if (inPort < g_p_computing_nodes_per_router && flit->sourceGroup != flit->destGroup) {
        /* Infer the offset between source and destination group */
        if (flit->destGroup > flit->sourceGroup) {
            aux1 = flit->destGroup - flit->sourceGroup;
            aux2 = flit->sourceGroup + (g_a_routers_per_group * g_h_global_ports_per_router + 1) - flit->destGroup;
        } else {
            aux1 = (flit->destGroup - flit->sourceGroup) * -1;
            aux2 = (g_a_routers_per_group * g_h_global_ports_per_router + 1) - flit->sourceGroup + flit->destGroup;            
        }
        offset_i = (aux1 < aux2) ? aux1 : aux2;
        /* Set the valiant misrouting destination to Group by default */
        flit->valMisDest = GROUP;
    }
    /* Control the misrouting destination based on the LITPR derived counter */
    if (offset_i != 1 && 
            inPort < g_p_computing_nodes_per_router && 
            flit->sourceGroup != flit->destGroup && 
            this->switchM->litprGetMostRestrictiveCounter(flit) >= g_litpr_th_change2sw)
        flit->valMisDest = NODE;
    /* Control the first local hop based on the LITPR derived global counter */
    if (inPort < g_p_computing_nodes_per_router && 
            flit->sourceGroup != flit->destGroup && 
            this->switchM->litprGetDerivedGlobalLinksSaturated() >= g_litpr_th_change2rrg)
        flit->globalMisPol = RRG_L;
    
    return tpr::enroute(flit, inPort, inVC);
}
